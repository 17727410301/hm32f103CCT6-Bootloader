/* ============================================================================
 * 文件说明（中文）
 * ----------------------------------------------------------------------------
 * 本文件是 UF2 Bootloader（基于 dapboot 改造）的「主入口文件」，包含：
 *   - 应用程序合法性校验（validate_application）。
 *   - 跳转到已烧录应用程序的实现（jump_to_application），含 Cortex-M
 *     向量表切换与主栈指针(MSP)重设。
 *   - main() 启动流程：决定是否进入 Bootloader 还是直接运行 App，
 *     并负责时钟/GPIO 初始化、USB MSC 引导盘（UF2）的启动与轮询。
 *
 * 启动决策逻辑：
 *   - 若 App 有效 且 被「强制进 App」标志触发 → 直接跳转 App。
 *   - 若 被「强制进 Bootloader」 或 App 无效 → 启动 USB MSC 引导盘，
 *     等待主机写入 UF2 固件；连续运行约 3 秒后若 App 已就绪则自动跳转 App。
 *   - 否则（App 有效且未强制进 Bootloader）→ 进入 App。
 *
 * 依赖的关键外部接口（在 target.c / uf2.c 等中实现）：
 *   target_clock_setup / target_gpio_setup / target_relocate_vector_table /
 *   target_pre_main / target_get_force_app / target_get_force_bootloader /
 *   target_get_serial_number / target_set_led / target_manifest_app /
 *   usb_setup / usb_msc_init / winusb_setup / ghostfat_1ms /
 *   read_block / write_block。
 * ==========================================================================*/

#include <string.h>
#include <libopencm3/cm3/vector.h>

#include "uf2.h"
#include "dapboot.h"
#include "target.h"
#include "usb_conf.h"
#include "webusb.h"
#include "winusb.h"
#include "config.h"
#include "backup.h"

#include <libopencm3/usb/msc.h>

/* ----------------------------------------------------------------------------
 * __set_MSP：直接改写 Cortex-M 的「主堆栈指针(MSP)」寄存器。
 *   参数 topOfMainStack 是应用程序向量表中记录的初始栈顶地址。
 *   跳转进入应用程序前必须用 MSP 指向 App 自己的栈，否则 App 一运行就会因
 *   栈错乱而 hardfault。这里用内联汇编 msr msp 实现（仅修改专用寄存器）。
 * --------------------------------------------------------------------------*/
static inline void __set_MSP(uint32_t topOfMainStack) 
{
    asm("msr msp, %0" : : "r" (topOfMainStack));
}

/* ----------------------------------------------------------------------------
 * validate_application：校验 App 基地址(APP_BASE_ADDRESS)处是否存在合法程序。
 *   原理：Cortex-M 向量表第 0 项(initial_sp_value)必须是「有效的主栈顶」，
 *   即必须落在芯片 SRAM 地址区间(0x2000_0000 起)。这里把读到的 SP 与上
 *   0x2FFE0000 掩码后比较 0x20000000：典型 SRAM 上限约 128~256KB，
 *   只要高 16 位为 0x2000 即认为 App 栈顶合法，从而判定 App 存在。
 *   返回：true=App 有效，false=无效(未烧录/被擦除)。
 * --------------------------------------------------------------------------*/
bool validate_application(void)
{
    if ((*(volatile uint32_t *)APP_BASE_ADDRESS & 0x2FFE0000) == 0x20000000) 
    {
        return true;
    }
    return false;
}

/* 声明 jump_to_application 永不返回（noreturn），便于编译器优化与告警。 */
static void jump_to_application(void) __attribute__ ((noreturn));

/* ----------------------------------------------------------------------------
 * jump_to_application：真正跳转到 App 执行。
 *   步骤：
 *   1) 取出 App 向量表指针（位于 APP_BASE_ADDRESS）。
 *   2) target_relocate_vector_table()：把中断向量表重定位到 App 所在位置
 *      （通常改写 VTOR 或把向量表复制到 SRAM 起始处）。
 *   3) target_pre_main()：执行 App 启动前必要的早期硬件初始化。
 *   4) __set_MSP()：把主栈指针切到 App 自己的栈顶。
 *   5) app_vector_table->reset()：调用 App 的复位向量（即 App 的入口函数），
 *      从此 CPU 控制权交给 App。
 *   6) while(1)：保险死循环（理论上不会执行到，因为 reset() 不会返回）。
 * --------------------------------------------------------------------------*/
static void jump_to_application(void) 
{
    vector_table_t* app_vector_table = (vector_table_t*)APP_BASE_ADDRESS;
    
    /* 使用应用程序自己的中断向量表 */
    /* 重定位中断向量表到 App 所在位置 */
    target_relocate_vector_table();

    /* 执行应用程序启动前必要的早期硬件初始化 */
    /* 执行 App 启动前的早期初始化（如关键时钟/外设） */
    target_pre_main();

    /* 初始化应用程序的主栈指针(MSP) */
    /* 把 MSP 切到 App 向量表记录的初始栈顶 */
    __set_MSP((uint32_t)(app_vector_table->initial_sp_value));

    /* 跳转到应用程序的入口(复位向量) */
    /* 调用 App 复位向量，CPU 控制权正式交给 App */
    app_vector_table->reset();
    
    while (1);
}

/* ----------------------------------------------------------------------------
 * 全局变量说明：
 *   msTimer    —— 软计时器，单位约 1ms，由 main 循环每累计 700 次循环自增 1，
 *                供 ghostfat / 自动跳转延时等使用。
 *   msc_started—— 外部变量(在 uf2.c 中定义)，指示 USB MSC 引导盘是否已启动。
 * --------------------------------------------------------------------------*/
uint32_t msTimer;
extern int msc_started;

/* ----------------------------------------------------------------------------
 * main：Bootloader 主函数。
 *   负责：校验 App → 决策进 Bootloader 还是 App → 初始化时钟/GPIO →
 *         启动 USB MSC(UF2)引导盘并轮询 → 条件满足时跳 App。
 * --------------------------------------------------------------------------*/
int main(void) 
{
    /* 先判断 Flash 中是否已存在合法的 App */
    bool appValid = validate_application();

    if(appValid) 
    {
        /* App 有效：打印其基地址与栈顶值，便于调试 */
        BL_DEBUG("Valid application found at 0x%08x : 0x%08x\n", APP_BASE_ADDRESS, *(volatile uint32_t *)APP_BASE_ADDRESS);
    } 
    else 
    {
        /* App 无效(未烧录/被擦除) */
        BL_DEBUG("No valid application found at 0x%08x\n", APP_BASE_ADDRESS);
    }

    /* 若 App 有效且被「强制进入 App」标志触发，则直接跳转运行 App */
    if (appValid && target_get_force_app()) 
    {
         jump_to_application();
         return 0;
    }
    
    /* 配置系统时钟(PLL/分频等)，使能后续外设所需时钟源 */
    /* 配置系统时钟 */
    target_clock_setup();

    /* 初始化 GPIO/LED（如状态指示灯、强制按键检测引脚等） */
    /* 初始化 GPIO/LED 等资源 */
    target_gpio_setup();

    /* 分支：进入 Bootloader 的条件是「强制进 Bootloader」或「App 无效」 */
    if (target_get_force_bootloader() || !appValid) 
    {
        /* 初始化并启动 USB 设备（MSC 引导盘 + WinUSB） */
        /* 启动 USB 相关初始化 */
        {
            /* 读取芯片唯一序列号并写入 USB 描述符，使每台设备盘符可被区分 */
            char serial[USB_SERIAL_NUM_LENGTH+1];
            serial[0] = '\0';
            target_get_serial_number(serial, USB_SERIAL_NUM_LENGTH);
            usb_set_serial_number(serial);
        }

        /* 创建 USB 设备实例 */
        usbd_device* usbd_dev = usb_setup();

        //dfu_setup(usbd_dev, &target_manifest_app, NULL, NULL);
        /* 初始化 USB 大容量存储(MSC)类，把设备模拟成一个 UF2 引导U盘：
         *   0x82=IN 端点, 64=IN 包大小, 0x01=OUT 端点, 64=OUT 包大小,
         *   厂商字符串 "TANYUAN", 产品字符串 "UF2 Bootloader",
         *   版本号 "42.00", UF2_NUM_BLOCKS=总的 UF2 块数(决定盘容量),
         *   read_block/write_block=主机读写 UF2 块时的回调。 */
       	usb_msc_init(usbd_dev, 0x82, 64, 0x01, 64, "Vispek", "UF2 Bootloader",
		    "42.00", UF2_NUM_BLOCKS, read_block, write_block);

        /* 配置 WinUSB，使 Windows 免装驱动即可识别该 MSC 设备 */
        winusb_setup(usbd_dev);

        /* 主循环：用 cycleCount 做粗略的循环计数来实现约 1ms 节拍，
         * 并在节拍内驱动 LED 呼吸、UF2 ghost FAT 计时与自动跳转。 */
        int cycleCount = 0;
        int br = 500;   /* LED 亮度(呼吸灯)基准值，当前仅作变量保留 */
        int d = 1;      /* LED 亮度变化步长 */

        /* 进入 USB 事件轮询主循环，永不退出(除非跳转 App) */
        while (1) 
        {
            
            cycleCount++;

            // 控制 LED 呼吸灯
            #if defined(HAVE_LED)
                target_set_led(cycleCount < br);
            #endif


            /* 累计足够循环次数 ≈ 1ms 时，推进软计时器 msTimer */
            if (cycleCount >= 700)
            {
                msTimer++;
                cycleCount = 0;

                /* 以下为「LED 呼吸灯」算法(br 在 10~700 之间往返)，

                 * 但 target_set_led 调用已被注释，故当前不会改变实际 LED。 */
                br += d;
                if (br > 700)       d = -2;
                else if (br < 10)   d = 2;

                // int v = msTimer % 500;
                // target_set_led(v < 50);

                /* UF2 ghost FAT 文件系统的每毫秒处理：
                 * 维护「虚拟 U 盘」超时/卸载、以及写入完成后自动复位等逻辑。 */
                ghostfat_1ms();

                /* 若 App 有效、且 MSC 尚未真正启动、且已持续运行超过约 3 秒
                 * (msTimer>3000)，则调用 target_manifest_app() 软复位/跳转进入 App，
                 * 实现「无操作后自动运行已烧录 App」的效果。 */
                if (appValid && !msc_started && msTimer > 3000) {
                    target_manifest_app();
                }
            }

            /* 处理所有挂起的 USB 中断/传输事件（必须持续轮询） */
            usbd_poll(usbd_dev);
        }
    } 
    else 
    {
        /* App 有效且未强制进 Bootloader：直接复位进入 App */
        BL_DEBUG("Resetting into application...");
        jump_to_application();
    }
    
    return 0;
}
