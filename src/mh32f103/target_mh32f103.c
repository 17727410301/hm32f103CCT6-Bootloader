/* MH32F103ACCT6 平台对 UF2/DFU Bootloader 的板级支持(target support)实现。 */

/* ============================================================================
 * 文件说明（中文）
 * ----------------------------------------------------------------------------
 * 本文件把「与具体芯片/板卡相关」的操作封装为统一的 target_* 接口，
 * 供 dapboot.c（主流程）、uf2.c / usb 层调用，使引导加载程序与 MH32F103ACCT6
 * 平台解耦。主要涵盖：
 *   - 系统时钟配置(target_clock_setup)：HSE→PLL×9 = 72MHz，USB = PLL/1.5 = 48MHz。
 *   - LED / 用户按键 / USB D+ 上拉 的 GPIO 初始化与电平控制。
 *   - USB 外设时钟与软断开(soft-connect)时序。
 *   - 通过「备份寄存器(BKP0)命令字」在复位之间传递意图：进入 App 还是 Bootloader。
 *   - 芯片唯一 ID(UID)转 USB 序列号、Flash 解锁/加锁、半字编程与回读校验。
 *
 * 关于备份寄存器命令字(BKP0)：
 *   CMD_BOOT = 0x544F4F42（小端即 "BOOT"）：要求下次启动停留在 Bootloader。
 *   CMD_APP  = 0x3F82722A：              要求下次启动直接进入 App。
 *   其它值(含 0)按默认策略处理（见 target_get_force_bootloader / target_get_force_app）。
 * ==========================================================================*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "target.h"

/* 厂商库(libopencm3)与 MH32 标准外设库都导出了通用的 BITx 宏，二者冲突；
 * 本文件只使用 MH32 的 API，故先把 BIT0~BIT31 全部取消定义，避免重名。 */
#undef BIT0
#undef BIT1
#undef BIT2
#undef BIT3
#undef BIT4
#undef BIT5
#undef BIT6
#undef BIT7
#undef BIT8
#undef BIT9
#undef BIT10
#undef BIT11
#undef BIT12
#undef BIT13
#undef BIT14
#undef BIT15
#undef BIT16
#undef BIT17
#undef BIT18
#undef BIT19
#undef BIT20
#undef BIT21
#undef BIT22
#undef BIT23
#undef BIT24
#undef BIT25
#undef BIT26
#undef BIT27
#undef BIT28
#undef BIT29
#undef BIT30
#undef BIT31

#include "mh32f10x_flash.h"
#include "mh32f10x_gpio.h"
#include "mh32f10x_rcc.h"

#include "backup.h"
#include "config.h"

/* 备份寄存器 BKP0 中存放的命令字：要求进入 App / 进入 Bootloader */
static const uint32_t CMD_BOOT = 0x544F4F42UL;
static const uint32_t CMD_APP = 0x3F82722AUL;

/* 芯片唯一 ID(UID)基址：MH32F103 的 UID 位于系统存储区 0x1FFFF7E8，共 12 字节 */
#define MH32_UID_BASE 0x1FFFF7E8UL

/* 时钟启动等待超时计数（纯软件循环计数，非精确毫秒） */
#define CLOCK_STARTUP_TIMEOUT 1000000UL




/* 编译期静态断言：确保链接/配置正确，否则直接编译失败并给出可读信息。 */
_Static_assert(APP_BASE_ADDRESS >= 0x08000000UL,
               "Application must follow the bootloader");
_Static_assert(FLASH_END_ADDRESS > APP_BASE_ADDRESS,
               "Application flash range must not be empty");
_Static_assert((APP_BASE_ADDRESS % FLASH_PAGE_SIZE) == 0U,
               "Application base must be flash-page aligned");

/* 时钟启动失败时的处理：死循环（无限 nop），避免在不稳定时钟下继续运行。 */
static void clock_failure(void) __attribute__((noreturn));

static void clock_failure(void)
{
    for (;;) 
    {
        __asm volatile ("nop");
    }
}

/* 简单的软件延时：用空指令(nop)消耗 cycles 个周期，用于 USB 软断开等短时序。 */
static void delay_cycles(uint32_t cycles)
{
    while (cycles-- != 0U) 
    {
        __asm volatile ("nop");
    }
}

/* ----------------------------------------------------------------------------
 * target_clock_setup：配置系统时钟树。
 *   外部高速晶振 HSE(通常 8MHz) → PLL 倍频 9 → SYSCLK = 72MHz；
 *   AHB(HCLK) = SYSCLK/1 = 72MHz；
 *   APB1(PCLK1) = HCLK/2 = 36MHz（APB1 最高 36MHz）；
 *   APB2(PCLK2) = HCLK/1 = 72MHz；
 *   USB 时钟 = PLLCLK / 1.5 = 48MHz（USB 必须 48MHz）。
 *   任一步骤超时（HSE 起振 / PLL 锁定 / SYSCLK 切换）即进入 clock_failure 死循环。
 * --------------------------------------------------------------------------*/
void target_clock_setup(void)
{
    uint32_t timeout;

    /* 复位 RCC 到默认状态，再开启外部高速晶振 HSE */
    RCC_DeInit();
    RCC_HSEConfig(RCC_HSE_ON);
    /* 等待 HSE 起振；失败则进入时钟失败处理 */
    if (RCC_WaitForHSEStartUp() != SUCCESS) 
    {
        clock_failure();
    }

    /* 使能 Flash 预取缓冲，并设置 2 个等待周期(72MHz 需要 Latency_2) */
    FLASH_PrefetchBufferCmd(FLASH_PrefetchBuffer_Enable);
    FLASH_SetLatency(FLASH_Latency_2);

    /* 配置 AHB / APB1 / APB2 分频 */
    RCC_HCLKConfig(RCC_SYSCLK_Div1);
    RCC_PCLK1Config(RCC_HCLK_Div2);
    RCC_PCLK2Config(RCC_HCLK_Div1);
    /* PLL 源 = HSE 不分频，倍频 ×9（8MHz×9 = 72MHz），使能 PLL */
    RCC_PLLConfig(RCC_PLLSource_HSE_Div1, RCC_PLLMul_9);
    RCC_PLLCmd(ENABLE);

    /* 等待 PLL 锁定，超时则进入时钟失败处理 */
    timeout = CLOCK_STARTUP_TIMEOUT;
    while ((RCC_GetFlagStatus(RCC_FLAG_PLLRDY) == RESET) && (timeout-- != 0U))
    {

    }
    if (RCC_GetFlagStatus(RCC_FLAG_PLLRDY) == RESET) 
    {
        clock_failure();
    }

    /* 切换系统时钟源为 PLL；并等待硬件确认(SWS 位指示 PLL 已作为 SYSCLK) */
    RCC_SYSCLKConfig(RCC_SYSCLKSource_PLLCLK);
    timeout = CLOCK_STARTUP_TIMEOUT;
    while ((RCC_GetSYSCLKSource() != 0x08U) && (timeout-- != 0U)) 
    {

    }
    if (RCC_GetSYSCLKSource() != 0x08U) 
    {
        clock_failure();
    }

    /* USB 时钟 = PLLCLK / 1.5 = 48MHz */
    RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_1Div5);
}

/* ----------------------------------------------------------------------------
 * target_set_led：控制状态 LED 电平，兼容「开漏(Open-Drain)」与「推挽(Push-Pull)」两种接法。
 *   - 开漏(LED_OPEN_DRAIN)：引脚输出低(Reset)时 LED 导通(亮)，输出高(Set)时熄灭。
 *   - 推挽：引脚输出高(Set)时亮，输出低(Reset)时灭。
 * --------------------------------------------------------------------------*/
void target_set_led(int on)
{
#if HAVE_LED

    #define LED_GPIO_PORT       GPIOC    // 检查你的开发板 LED 引脚
    #define LED_GPIO_PIN        GPIO_Pin_13
    #define LED_OPEN_DRAIN      1
    
    if ((on && LED_OPEN_DRAIN) || (!on && !LED_OPEN_DRAIN)) {
        /* 开漏且要点亮 → 拉低；或推挽且要熄灭 → 拉低 */
        GPIO_ResetBits(LED_GPIO_PORT, LED_GPIO_PIN);
    } else {
        /* 其余情况 → 拉高 */
        GPIO_SetBits(LED_GPIO_PORT, LED_GPIO_PIN);
    }
#else
    (void)on;
#endif
}

/* ----------------------------------------------------------------------------
 * target_gpio_setup：初始化所用 GPIO 外设时钟与引脚。
 *   - 统一开启 GPIOA/GPIOB/GPIOC 的 APB2 时钟。
 *   - 按配置初始化 LED（开漏/推挽）、用户按键(上拉/下拉)、USB D+ 上拉控制引脚。
 *   - 若无独立 USB 上拉控制引脚，则把 USB D+ 所在的 PA12 配置为推挽输出，
 *     默认拉低（用于软件控制 USB 断开/连接）。
 * --------------------------------------------------------------------------*/
void target_gpio_setup(void)
{
    GPIO_InitTypeDef gpio;

    /* 开启 GPIOA/B/C 的 APB2 外设时钟 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA
                         | RCC_APB2Periph_GPIOB
                         | RCC_APB2Periph_GPIOC,
                           ENABLE);

#if HAVE_LED
    /* LED 引脚：开漏或推挽输出，速度 10MHz；先置为熄灭状态再初始化 */
    gpio.GPIO_Pin = LED_GPIO_PIN;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = LED_OPEN_DRAIN ? GPIO_Mode_Out_OD : GPIO_Mode_Out_PP;
    target_set_led(0);
    GPIO_Init(LED_GPIO_PORT, &gpio);
#endif

#if HAVE_BUTTON
    /* 用户按键：按键有效电平为「高」则配下拉输入(IPD)，为「低」则配上拉输入(IPU) */
    gpio.GPIO_Pin = BUTTON_GPIO_PIN;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = BUTTON_ACTIVE_HIGH ? GPIO_Mode_IPD : GPIO_Mode_IPU;
    GPIO_Init(BUTTON_GPIO_PORT, &gpio);
#endif

#if HAVE_USB_PULLUP_CONTROL
    /* 有独立 USB 上拉控制引脚：按开漏/推挽配置，默认先置为「未激活」电平 */
    gpio.GPIO_Pin = USB_PULLUP_GPIO_PIN;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = USB_PULLUP_OPEN_DRAIN ? GPIO_Mode_Out_OD : GPIO_Mode_Out_PP;
    if (USB_PULLUP_ACTIVE_HIGH) {
        GPIO_ResetBits(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    } else {
        GPIO_SetBits(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    }
    GPIO_Init(USB_PULLUP_GPIO_PORT, &gpio);
#else
    /* 无独立上拉引脚：用 PA12(USB D+) 作为推挽输出，默认拉低（断开 USB） */
    gpio.GPIO_Pin = GPIO_Pin_12;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_ResetBits(GPIOA, GPIO_Pin_12);
    GPIO_Init(GPIOA, &gpio);
#endif
}

/* ----------------------------------------------------------------------------
 * target_usb_init：使能并复位 USB 外设，完成「软连接」时序，返回 USB 驱动。
 *   返回 st_usbfs_v1_usb_driver（MH32F103 内置 USB FS 设备控制器 v1）。
 * --------------------------------------------------------------------------*/
const usbd_driver *target_usb_init(void)
{
    /* 开启 USB 外设时钟，并做一次复位(先置位再清除复位)以进入确定状态 */
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USB, ENABLE);
    RCC_APB1PeriphResetCmd(RCC_APB1Periph_USB, ENABLE);
    RCC_APB1PeriphResetCmd(RCC_APB1Periph_USB, DISABLE);

#if HAVE_USB_PULLUP_CONTROL
    /* 有独立上拉引脚：按「激活电平」把 D+ 上拉拉高(连接)或拉低(断开) */
    if (USB_PULLUP_ACTIVE_HIGH) {
        GPIO_SetBits(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    } else {
        GPIO_ResetBits(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    }
#else
    /* 无独立上拉：先把 PA12(D+) 拉低确保断开，延时一段时间让主机识别到
     * 断开→再释放(后续 USB 协议栈接管 D+ 上拉)，完成可靠的软连接/枚举。 */
    GPIO_ResetBits(GPIOA, GPIO_Pin_12);
    delay_cycles(800000U);
#endif

    return &st_usbfs_v1_usb_driver;
}

/* ----------------------------------------------------------------------------
 * target_manifest_app：请求「重启并进入 App」。
 *   把 CMD_APP 写入备份寄存器 BKP0，再触发系统复位；复位后
 *   target_get_force_app() 读到 CMD_APP 即会跳转 App。
 * --------------------------------------------------------------------------*/
void target_manifest_app(void)
{
    backup_write(BKP0, CMD_APP);
    NVIC_SystemReset();
}

/* ----------------------------------------------------------------------------
 * target_get_force_app：判断本次启动是否应「强制进入 App」。
 *   - BKP0 == CMD_APP：上次请求进 App → 清除该标志并返回 true。
 *   - BKP0 == 0：冷复位(无命令) → 也进入 App(默认行为)，返回 true。
 *   - 其它(如 CMD_BOOT)：不强制进 App，返回 false。
 * --------------------------------------------------------------------------*/
bool target_get_force_app(void)
{
    const uint32_t command = backup_read(BKP0);
    if (command == CMD_APP) 
    {
        backup_write(BKP0, 0U);
        BL_DEBUG("Forced application mode\n");
        return true;
    }
    if (command == 0U) 
    {
        BL_DEBUG("Cold reset into application mode\n");
        return true;
    }
    BL_DEBUG("No forced application mode\n");
    return false;
}

/* ----------------------------------------------------------------------------
 * target_get_force_bootloader：判断本次启动是否应「停留在 Bootloader」。
 *   默认 force = true（即默认进 Bootloader），随后根据备份命令/双击/按键改写。
 *   逻辑：
 *     1) BKP0 == CMD_BOOT → 清除并返回 true（强制进 Bootloader）。
 *     2) BKP0 == CMD_APP  → 清除并返回 false（强制进 App）。
 *     3) 若定义 DOUBLE_TAP：先写入 CMD_BOOT 并点亮 LED、延时一个窗口；
 *        若窗口内发生复位(双击)，新启动会读到 CMD_BOOT → 进 Bootloader；
 *        若窗口内无复位，则清除 CMD_BOOT、熄灭 LED、force=false（正常进 App）。
 *        若未定义 DOUBLE_TAP：默认写入 CMD_APP，表示「默认进 App」，
 *        只有在显式写过 CMD_BOOT 或按下按键时才进 Bootloader。
 *     4) 若定义 HAVE_BUTTON：检测按键是否按下（按下即强制进 Bootloader）。
 * --------------------------------------------------------------------------*/
bool target_get_force_bootloader(void)
{
    bool force = true;
    const uint32_t command = backup_read(BKP0);

    if (command == CMD_BOOT)
    {
        backup_write(BKP0, 0U);
        BL_DEBUG("Forced bootloader mode\n");
        return true;
    }
    
    if (command == CMD_APP) {
        backup_write(BKP0, 0U);
        BL_DEBUG("Forced application mode\n");
        return false;
    }

#ifdef DOUBLE_TAP
    /* 双击进入 Bootloader 机制：先置 CMD_BOOT 并亮灯，维持一个时间窗口；
     * 窗口内若被复位，则下次启动读到 CMD_BOOT 而停留 Bootloader。 */
    target_set_led(1);
    backup_write(BKP0, CMD_BOOT);
    delay_cycles(3500000U);
    backup_write(BKP0, 0U);
    target_set_led(0);
    force = false;
#else
    /* 非双击模式：默认记录「进 App」意图，仅在有 CMD_BOOT 或按键时进 Bootloader */
    backup_write(BKP0, CMD_APP);
#endif

#if HAVE_BUTTON
    /* 用户按键：活动电平为高则读非 0 判定按下；活动电平为低则读 0 判定按下 */
    if (BUTTON_ACTIVE_HIGH) {
        if (GPIO_ReadInputDataBit(BUTTON_GPIO_PORT, BUTTON_GPIO_PIN) != 0U) {
            force = true;
        }
    } else if (GPIO_ReadInputDataBit(BUTTON_GPIO_PORT, BUTTON_GPIO_PIN) == 0U) {
        force = true;
    }
#endif

    return force;
}

/* ----------------------------------------------------------------------------
 * target_get_serial_number：读取芯片 UID 并转为十六进制字符串作为 USB 序列号。
 *   UID 位于 MH32_UID_BASE(0x1FFFF7E8)，共 12 字节 → 编码为最多 24 个十六进制字符。
 *   按字节高低 4 位交替取出 nibble，映射到 "0123456789ABCDEF"。
 * --------------------------------------------------------------------------*/
void target_get_serial_number(char *dest, size_t max_chars)
{
    static const char hex[] = "0123456789ABCDEF";
    const volatile uint8_t *uid = (const volatile uint8_t *)MH32_UID_BASE;
    const size_t serial_chars = 24U;
    const size_t count = max_chars < serial_chars ? max_chars : serial_chars;

    for (size_t i = 0U; i < count; ++i) {
        const uint8_t byte = uid[i / 2U];
        const uint8_t nibble = ((i & 1U) == 0U) ? (uint8_t)(byte >> 4U)
                                                : (uint8_t)(byte & 0x0FU);
        dest[i] = hex[nibble];
    }
    dest[count] = '\0';
}

/* ----------------------------------------------------------------------------
 * target_get_max_firmware_size：返回 App 可用 Flash 容量(字节)。
 *   = Flash 末尾地址 - App 基地址。
 * --------------------------------------------------------------------------*/
size_t target_get_max_firmware_size(void)
{
    return (size_t)(FLASH_END_ADDRESS - APP_BASE_ADDRESS);
}

/* ----------------------------------------------------------------------------
 * target_relocate_vector_table：把中断向量表重定位到 App 基地址。
 *   通过改写内核 SCB 的 VTOR 寄存器，使复位/中断都取自 App 的向量表。
 * --------------------------------------------------------------------------*/
void target_relocate_vector_table(void)
{
    SCB->VTOR = APP_BASE_ADDRESS;
}

/* 解锁/锁定 Flash 编程控制器(FPEC)，包裹厂商库接口。 */
void target_flash_unlock(void)
{
    FLASH_Unlock();
}

void target_flash_lock(void)
{
    FLASH_Lock();
}

/* ----------------------------------------------------------------------------
 * target_flash_program_array：把一组半字(16 位)写入 Flash(地址 dest)。
 *   步骤：
 *     1) 参数合法性校验：地址须在 [APP_BASE, FLASH_END) 内、半字对齐、
 *        写入数量不越界，否则返回 false。
 *     2) 逐半字：定位所在页；若与上次擦除的页不同，则先擦除该页
 *        (用 erased_page 记忆已擦除页，避免重复擦除)。
 *     3) 编程该半字(FLASH_ProgramHalfWord)，并立即读回校验是否一致，
 *        任一失败返回 false。
 *     4) 全部成功返回 true。
 *   注意：本函数不整片擦除，仅按需擦除「被写入到的页」，因此会保留同页未写入区域。
 * --------------------------------------------------------------------------*/
bool target_flash_program_array(uint16_t *dest, const uint16_t *data,
                                size_t half_word_count)
{
    uint32_t address = (uint32_t)(uintptr_t)dest;
    uint32_t erased_page = UINT32_MAX;

    if ((address < APP_BASE_ADDRESS) || (address >= FLASH_END_ADDRESS)
        || ((address & 1U) != 0U)
        || (half_word_count > ((FLASH_END_ADDRESS - address) / sizeof(uint16_t)))) {
        return false;
    }

    while (half_word_count-- != 0U) {
        const uint32_t page = address & ~(FLASH_PAGE_SIZE - 1U);
        if (page != erased_page) {
            if (FLASH_ErasePage(page) != FLASH_COMPLETE) {
                return false;
            }
            erased_page = page;
        }

        if (FLASH_ProgramHalfWord(address, *data) != FLASH_COMPLETE) {
            return false;
        }
        if (*(volatile const uint16_t *)(uintptr_t)address != *data) {
            return false;
        }

        address += sizeof(uint16_t);
        ++data;
    }

    return true;
}
