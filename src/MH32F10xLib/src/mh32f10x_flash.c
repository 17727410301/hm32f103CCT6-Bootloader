/* Includes ------------------------------------------------------------------*/
#include "mh32f10x_flash.h"

/* ============================================================================
 * 文件说明（中文）
 * ----------------------------------------------------------------------------
 * 本文件是 MH32F10x 系列 MCU 的「Flash 存储器标准外设驱动库」(StdPeriph Driver)
 * 的实现文件（mh32f10x_flash.c）。
 *
 * 主要功能：
 *   - 配置 Flash 访问控制器（等待周期 Latency、半周期访问、预取缓冲）。
 *   - 解锁/锁定 Flash 编程擦除控制器（FPEC）。
 *   - 页擦除、全片擦除、选项字节擦除。
 *   - 字（Word）/半字（HalfWord）编程，以及选项字节编程。
 *   - 写保护、读保护（RDP）、用户选项字节（IWDG/RST_STOP/RST_STDBY）配置。
 *   - 双 Bank 架构（MH32F10X_XL 高密度/超大容量型号）的分别管理与启动 Bank 选择。
 *   - 状态查询、标志位查询/清除、中断配置与「等待上一次操作完成」轮询。
 *
 * 关于双 Bank（仅 MH32F10X_XL 型号）：
 *   - Bank1 固定 512KB（256 页，每页 2KB）；Bank2 最多 512KB。
 *   - 通过宏 MH32F10X_XL 区分编译：定义了该宏时，代码会按地址落在 Bank1 还是
 *     Bank2 分别操作 FLASH->CR/AR/SR 或 FLASH->CR2/AR2/SR2 等寄存器。
 *   - 其余型号只有单 Bank，相关 XL 专属函数被 #ifdef 排除。
 *
 * 注意：本文件为厂商库源码，请勿随意改动其中的寄存器操作和掩码定义，
 *       否则可能导致 Flash 编程失败甚至锁死芯片。
 * ==========================================================================*/

/** @addtogroup MH32F10x_StdPeriph_Driver
  * @{
  */

/** @defgroup FLASH 
  * @brief FLASH driver modules
  * @{
  */ 

/** @defgroup FLASH_Private_TypesDefinitions
  * @{
  */

/**
  * @}
  */ 

/** @defgroup FLASH_Private_Defines
  * @{
  */ 

/* Flash Access Control Register bits */
/* Flash 访问控制器(FLASH->ACR)各控制位/域的掩码定义：
   用来在改写 ACR 时只清除/保留相应位，避免影响其它位。 */
#define ACR_LATENCY_Mask         ((uint32_t)0x00000038)   /* LATENCY[2:0] 等待周期域的掩码（取反后与运算可清掉该域） */
#define ACR_HLFCYA_Mask          ((uint32_t)0xFFFFFFF7)   /* HLFCYA 半周期访问使能位的「清零掩码」（bit3=0，其余为1） */
#define ACR_PRFTBE_Mask          ((uint32_t)0xFFFFFFEF)   /* PRFTBE 预取缓冲使能位的「清零掩码」（bit4=0，其余为1） */

/* Flash Access Control Register bits */
/* ACR_PRFTBS：预取缓冲状态位（只读），为 1 表示预取缓冲已开启。 */
#define ACR_PRFTBS_Mask          ((uint32_t)0x00000020) 

/* Flash Control Register bits */
/* Flash 控制寄存器(FLASH->CR / CR2)各控制位的「置位值」与「清零(复位)值」掩码。
   *Set 用于在 CR 中置 1 启动某项操作；*Reset 用于在操作完成后清 0 关闭该项。 */
#define CR_PG_Set                ((uint32_t)0x00000001)   /* PG：编程位 */
#define CR_PG_Reset              ((uint32_t)0x00001FFE)   /* 清除 PG 位的掩码（保留其它控制位） */
#define CR_PER_Set               ((uint32_t)0x00000002)   /* PER：页擦除位 */
#define CR_PER_Reset             ((uint32_t)0x00001FFD)   /* 清除 PER 位的掩码 */
#define CR_MER_Set               ((uint32_t)0x00000004)   /* MER：全片擦除位 */
#define CR_MER_Reset             ((uint32_t)0x00001FFB)   /* 清除 MER 位的掩码 */
#define CR_OPTPG_Set             ((uint32_t)0x00000010)   /* OPTPG：选项字节编程位 */
#define CR_OPTPG_Reset           ((uint32_t)0x00001FEF)   /* 清除 OPTPG 位的掩码 */
#define CR_OPTER_Set             ((uint32_t)0x00000020)   /* OPTER：选项字节擦除位 */
#define CR_OPTER_Reset           ((uint32_t)0x00001FDF)   /* 清除 OPTER 位的掩码 */
#define CR_STRT_Set              ((uint32_t)0x00000040)   /* STRT：启动一次擦除/编程操作 */
#define CR_LOCK_Set              ((uint32_t)0x00000080)   /* LOCK：锁定 FPEC（写入即锁定，只能复位解锁） */

/* FLASH Mask */
/* 选项字节相关掩码：读保护位(RDPRT)以及四个写保护字(WRP0~WRP3)各自在 32 位寄存器中的字节位置。 */
#define RDPRT_Mask               ((uint32_t)0x00000002)   /* OBR 中读保护(RDPRT)位的掩码 */
#define WRP0_Mask                ((uint32_t)0x000000FF)   /* 写保护字 0 对应低字节 */
#define WRP1_Mask                ((uint32_t)0x0000FF00)   /* 写保护字 1 对应第二字节 */
#define WRP2_Mask                ((uint32_t)0x00FF0000)   /* 写保护字 2 对应第三字节 */
#define WRP3_Mask                ((uint32_t)0xFF000000)   /* 写保护字 3 对应高字节 */
#define OB_USER_BFB2             ((uint16_t)0x0008)        /* 用户选项字节中 BFB2 位：选择从 Bank2 启动 */

/* FLASH Keys */
/* Flash 解锁/选项字节解锁密钥（解锁序列必须依次写入 KEY1、KEY2）。 */
#define RDP_Key                  ((uint16_t)0x00A5)        /* 读保护「解除」密钥；将该值写入 RDP 即取消读保护 */
#define FLASH_KEY1               ((uint32_t)0x45670123)   /* 解锁密钥第一阶段 */
#define FLASH_KEY2               ((uint32_t)0xCDEF89AB)   /* 解锁密钥第二阶段 */

/* FLASH BANK address */
/* Bank1 的结束地址（不含）。Bank1 范围 0x08000000 ~ 0x0807FFFF（512KB）。
   用于判断某个地址落在 Bank1 还是 Bank2。 */
#define FLASH_BANK1_END_ADDRESS   ((uint32_t)0x807FFFF)

/**
  * @}
  */ 

/** @defgroup FLASH_Private_Macros
  * @{
  */

/**
  * @}
  */ 

/** @defgroup FLASH_Private_Variables
  * @{
  */

/**
  * @}
  */ 

/** @defgroup FLASH_Private_FunctionPrototypes
  * @{
  */
  
/**
  * @}
  */

/** @defgroup FLASH_Private_Functions
  * @{
  */

/**
@code  

【中文补充说明：本驱动能力矩阵】
 本驱动提供配置并编程所有 MH32F10x 设备 Flash 的函数，含最新 MH32F10x_XL 大容量型号。
 
 MH32F10x_XL 设备最多 1MB Flash，采用双 Bank 架构以支持「读-写同时(RWW)」：
    - Bank1：固定 512KB（256 页，每页 2KB）
    - Bank2：最多 512KB（最多 256 页，每页 2KB）
 其余 MH32F10x 设备只有单 Bank，Flash 最大 512KB。

 V3.3.0 起，部分函数被更新、并新增了专用于 XL 的函数：一部分函数同时管理所有设备，
 另一部分仅专用于 XL 设备。

 下表列出各可用函数及其适用的 MH32F10x 设备（Yes/No）。
 （原文表格保留于下方，供对照查阅。）
      
   ***************************************************
   * Legacy functions used for all MH32F10x devices *
   ***************************************************
   +----------------------------------------------------------------------------------------------------------------------------------+
   |       Functions prototypes         |MH32F10x_XL|Other MH32F10x|    Comments                                                    |
   |                                    |   devices  |  devices      |                                                                |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_SetLatency                    |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_HalfCycleAccessCmd            |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_PrefetchBufferCmd             |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_Unlock                        |    Yes     |      Yes      | - For MH32F10X_XL devices: unlock Bank1 and Bank2.            |
   |                                    |            |               | - For other devices: unlock Bank1 and it is equivalent         |
   |                                    |            |               |   to FLASH_UnlockBank1 function.                               |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_Lock                          |    Yes     |      Yes      | - For MH32F10X_XL devices: lock Bank1 and Bank2.              |
   |                                    |            |               | - For other devices: lock Bank1 and it is equivalent           |
   |                                    |            |               |   to FLASH_LockBank1 function.                                 |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ErasePage                     |    Yes     |      Yes      | - For MH32F10X_XL devices: erase a page in Bank1 and Bank2    |
   |                                    |            |               | - For other devices: erase a page in Bank1                     |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_EraseAllPages                 |    Yes     |      Yes      | - For MH32F10X_XL devices: erase all pages in Bank1 and Bank2 |
   |                                    |            |               | - For other devices: erase all pages in Bank1                  |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_EraseOptionBytes              |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ProgramWord                   |    Yes     |      Yes      | Updated to program up to 1MByte (depending on the used device) |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ProgramHalfWord               |    Yes     |      Yes      | Updated to program up to 1MByte (depending on the used device) |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ProgramOptionByteData         |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_EnableWriteProtection         |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ReadOutProtection             |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_UserOptionByteConfig          |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetUserOptionByte             |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetWriteProtectionOptionByte  |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetReadOutProtectionStatus    |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetPrefetchBufferStatus       |    Yes     |      Yes      | No change                                                      |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ITConfig                      |    Yes     |      Yes      | - For MH32F10X_XL devices: enable Bank1 and Bank2's interrupts|
   |                                    |            |               | - For other devices: enable Bank1's interrupts                 |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetFlagStatus                 |    Yes     |      Yes      | - For MH32F10X_XL devices: return Bank1 and Bank2's flag status|
   |                                    |            |               | - For other devices: return Bank1's flag status                |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_ClearFlag                     |    Yes     |      Yes      | - For MH32F10X_XL devices: clear Bank1 and Bank2's flag       |
   |                                    |            |               | - For other devices: clear Bank1's flag                        |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_GetStatus                     |    Yes     |      Yes      | - Return the status of Bank1 (for all devices)                 |
   |                                    |            |               |   equivalent to FLASH_GetBank1Status function                  |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_WaitForLastOperation          |    Yes     |      Yes      | - Wait for Bank1 last operation (for all devices)              |
   |                                    |            |               |   equivalent to: FLASH_WaitForLastBank1Operation function      |
   +----------------------------------------------------------------------------------------------------------------------------------+

   ************************************************************************************************************************
   * New functions used for all MH32F10x devices to manage Bank1:                                                        *
   *   - These functions are mainly useful for MH32F10X_XL density devices, to have separate control for Bank1 and bank2 *
   *   - For other devices, these functions are optional (covered by functions listed above)                              *
   ************************************************************************************************************************
   +----------------------------------------------------------------------------------------------------------------------------------+
   |       Functions prototypes         |MH32F10X_XL|Other MH32F10x|    Comments                                                    |
   |                                    |   devices  |  devices      |                                                                |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_UnlockBank1                  |    Yes     |      Yes      | - Unlock Bank1                                                 |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_LockBank1                     |    Yes     |      Yes      | - Lock Bank1                                                   |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_EraseAllBank1Pages           |    Yes     |      Yes      | - Erase all pages in Bank1                                     |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_GetBank1Status               |    Yes     |      Yes      | - Return the status of Bank1                                   |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_WaitForLastBank1Operation    |    Yes     |      Yes      | - Wait for Bank1 last operation                                |
   +----------------------------------------------------------------------------------------------------------------------------------+

   *****************************************************************************
   * New Functions used only with MH32F10X_XL density devices to manage Bank2 *
   *****************************************************************************
   +----------------------------------------------------------------------------------------------------------------------------------+
   |       Functions prototypes         |MH32F10X_XL|Other MH32F10x|    Comments                                                    |
   |                                    |   devices  |  devices      |                                                                |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_UnlockBank2                  |    Yes     |      No       | - Unlock Bank2                                                 |
   |----------------------------------------------------------------------------------------------------------------------------------|
   |FLASH_LockBank2                     |    Yes     |      No       | - Lock Bank2                                                   |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_EraseAllBank2Pages           |    Yes     |      No       | - Erase all pages in Bank2                                     |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_GetBank2Status               |    Yes     |      No       | - Return the status of Bank2                                   |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_WaitForLastBank2Operation    |    Yes     |      No       | - Wait for Bank2 last operation                                |
   |----------------------------------------------------------------------------------------------------------------------------------|
   | FLASH_BootConfig                   |    Yes     |      No       | - Configure to boot from Bank1 or Bank2                        |
   +----------------------------------------------------------------------------------------------------------------------------------+
@endcode
*/

/**
  * @brief  Sets the code latency value.
  *         【中文】设置 Flash 代码等待周期数（Latency）。
  *         当 CPU 主频较高时，Flash 取指需要插入等待周期，否则会读取错误。
  *         典型配置：0 等待(≤24MHz)、1 等待(≤48MHz)、2 等待(≤72MHz)。
  * @note   This function can be used for all MH32F10X_XL devices.
  * @param  FLASH_Latency: specifies the FLASH Latency value.
  *   This parameter can be one of the following values:
  *     @arg FLASH_Latency_0: FLASH Zero Latency cycle
  *     @arg FLASH_Latency_1: FLASH One Latency cycle
  *     @arg FLASH_Latency_2: FLASH Two Latency cycles
  * @retval None
  */
void FLASH_SetLatency(uint32_t FLASH_Latency)
{
  uint32_t tmpreg = 0;
  
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_LATENCY(FLASH_Latency));
  
  /* 读取 ACR 寄存器 */
  tmpreg = FLASH->ACR;  
  
  /* 先清掉 LATENCY 域（保留其它位），再写入新的等待周期值 */
  tmpreg &= ACR_LATENCY_Mask;
  tmpreg |= FLASH_Latency;
  
  /* 写回 ACR 寄存器 */
  FLASH->ACR = tmpreg;
}

/**
  * @brief  Enables or disables the Half cycle flash access.
  *         【中文】使能或禁止 Flash 半周期访问。
  *         在 CPU 主频较低（如 8MHz）时可开启，以在读取 Flash 时省一点功耗；
  *         主频较高时必须关闭，否则不稳定。
  * @note   This function can be used for all MH32F10X_XL devices.
  * @param  FLASH_HalfCycleAccess: specifies the FLASH Half cycle Access mode.
  *   This parameter can be one of the following values:
  *     @arg FLASH_HalfCycleAccess_Enable: FLASH Half Cycle Enable
  *     @arg FLASH_HalfCycleAccess_Disable: FLASH Half Cycle Disable
  * @retval None
  */
void FLASH_HalfCycleAccessCmd(uint32_t FLASH_HalfCycleAccess)
{
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_HALFCYCLEACCESS_STATE(FLASH_HalfCycleAccess));
  
  /* 清掉 HLFCYA 位后写入新状态（Enable 时该位为 0，Disable 时为 1，故用清零掩码+或运算） */
  FLASH->ACR &= ACR_HLFCYA_Mask;
  FLASH->ACR |= FLASH_HalfCycleAccess;
}

/**
  * @brief  Enables or disables the Prefetch Buffer.
  *         【中文】使能或禁止 Flash 预取缓冲。
  *         预取缓冲可在 CPU 取指的同时预读后续指令，提升执行效率；
  *         开启后需等待 PRFTBS 状态位置 1 才表示生效。
  * @note   This function can be used for all MH32F10x devices.
  * @param  FLASH_PrefetchBuffer: specifies the Prefetch buffer status.
  *   This parameter can be one of the following values:
  *     @arg FLASH_PrefetchBuffer_Enable: FLASH Prefetch Buffer Enable
  *     @arg FLASH_PrefetchBuffer_Disable: FLASH Prefetch Buffer Disable
  * @retval None
  */
void FLASH_PrefetchBufferCmd(uint32_t FLASH_PrefetchBuffer)
{
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_PREFETCHBUFFER_STATE(FLASH_PrefetchBuffer));
  
  /* 清掉 PRFTBE 位后写入新状态（Enable 时该位为 1，Disable 时为 0） */
  FLASH->ACR &= ACR_PRFTBE_Mask;
  FLASH->ACR |= FLASH_PrefetchBuffer;
}

/**
  * @brief  Unlocks the FLASH Program Erase Controller.
  *         【中文】解锁 Flash 编程擦除控制器(FPEC)。
  *         上电后 FPEC 处于锁定状态，任何编程/擦除前必须先解锁。
  *         解锁需按序写入两个密钥 KEY1、KEY2（写错顺序/数值不会解锁）。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices this function unlocks Bank1 and Bank2.
  *         - For all other devices it unlocks Bank1 and it is equivalent 
  *           to FLASH_UnlockBank1 function.. 
  * @param  None
  * @retval None
  */
void FLASH_Unlock(void)
{
  /* 解锁 Bank1 的 FPEC（写入解锁密钥序列）*/
  FLASH->KEYR = FLASH_KEY1;
  FLASH->KEYR = FLASH_KEY2;

#ifdef MH32F10X_XL
  /* 解锁 Bank2 的 FPEC（写入解锁密钥序列）*/
  FLASH->KEYR2 = FLASH_KEY1;
  FLASH->KEYR2 = FLASH_KEY2;
#endif /* MH32F10X_XL */
}
/**
  * @brief  Unlocks the FLASH Bank1 Program Erase Controller.
  *         【中文】仅解锁 Bank1 的 FPEC。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices this function unlocks Bank1.
  *         - For all other devices it unlocks Bank1 and it is 
  *           equivalent to FLASH_Unlock function.
  * @param  None
  * @retval None
  */
void FLASH_UnlockBank1(void)
{
  /* 解锁 Bank1 的 FPEC（写入解锁密钥序列）*/
  FLASH->KEYR = FLASH_KEY1;
  FLASH->KEYR = FLASH_KEY2;
}

#ifdef MH32F10X_XL
/**
  * @brief  Unlocks the FLASH Bank2 Program Erase Controller.
  *         【中文】仅解锁 Bank2 的 FPEC（仅 XL 大容量型号存在）。
  * @note   This function can be used only for MH32F10X_XL density devices.
  * @param  None
  * @retval None
  */
void FLASH_UnlockBank2(void)
{
  /* 解锁 Bank2 的 FPEC（写入解锁密钥序列）*/
  FLASH->KEYR2 = FLASH_KEY1;
  FLASH->KEYR2 = FLASH_KEY2;

}
#endif /* MH32F10X_XL */

/**
  * @brief  Locks the FLASH Program Erase Controller.
  *         【中文】锁定 Flash 编程擦除控制器(FPEC)。
  *         写入 CR 的 LOCK 位即锁定；锁定后只能通过系统复位解锁，
  *         无法用软件再次写入密钥解除（除非复位后重新解锁）。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices this function Locks Bank1 and Bank2.
  *         - For all other devices it Locks Bank1 and it is equivalent 
  *           to FLASH_LockBank1 function.
  * @param  None
  * @retval None
  */
void FLASH_Lock(void)
{
  /* 置 LOCK 位以锁定 Bank1 的 FPEC 与 CR 寄存器 */
  FLASH->CR |= CR_LOCK_Set;

#ifdef MH32F10X_XL
  /* 置 LOCK 位以锁定 Bank2 的 FPEC 与 CR 寄存器 */
  FLASH->CR2 |= CR_LOCK_Set;
#endif /* MH32F10X_XL */
}

/**
  * @brief  Locks the FLASH Bank1 Program Erase Controller.
  *         【中文】仅锁定 Bank1 的 FPEC。
  * @note   this function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices this function Locks Bank1.
  *         - For all other devices it Locks Bank1 and it is equivalent 
  *           to FLASH_Lock function.
  * @param  None
  * @retval None
  */
void FLASH_LockBank1(void)
{
  /* 置 LOCK 位以锁定 Bank1 的 FPEC 与 CR 寄存器 */
  FLASH->CR |= CR_LOCK_Set;
}

#ifdef MH32F10X_XL
/**
  * @brief  Locks the FLASH Bank2 Program Erase Controller.
  *         【中文】仅锁定 Bank2 的 FPEC（仅 XL 大容量型号存在）。
  * @note   This function can be used only for MH32F10X_XL density devices.
  * @param  None
  * @retval None
  */
void FLASH_LockBank2(void)
{
  /* 置 LOCK 位以锁定 Bank2 的 FPEC 与 CR 寄存器 */
  FLASH->CR2 |= CR_LOCK_Set;
}
#endif /* MH32F10X_XL */

/**
  * @brief  Erases a specified FLASH page.
  *         【中文】擦除指定地址所在的一页 Flash。
  *         操作流程：等待上一次操作完成 → 置 PER 位 → 写页起始地址到 AR →
  *         置 STRT 启动 → 等待完成 → 清 PER 位。
  *         注意：擦除最小单位是「页」，即使只改一个字节也要整页擦除。
  * @note   This function can be used for all MH32F10x devices.
  * @param  Page_Address: The page address to be erased.
  *         【中文】传入该页的起始地址（需按页对齐）。
  * @retval FLASH Status: The returned value can be: FLASH_BUSY, FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_ErasePage(uint32_t Page_Address)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_ADDRESS(Page_Address));

#ifdef MH32F10X_XL
  if(Page_Address < FLASH_BANK1_END_ADDRESS)  
  {
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank1Operation(EraseTimeout);
    if(status == FLASH_COMPLETE)
    { 
      /* 若上一次操作已完成，则继续擦除该页 */
      /* 置 PER 位，选择「页擦除」模式 */
      FLASH->CR|= CR_PER_Set;
      /* 写入待擦除页的起始地址 */
      FLASH->AR = Page_Address; 
      /* 置 STRT 位，启动擦除 */
      FLASH->CR|= CR_STRT_Set;
    
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank1Operation(EraseTimeout);

      /* 清除 PER 位（关闭页擦除模式）*/
      /* 擦除完成后清除 PER 位，避免误触发后续擦除 */
      FLASH->CR &= CR_PER_Reset;
    }
  }
  else
  {
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank2Operation(EraseTimeout);
    if(status == FLASH_COMPLETE)
    { 
      /* 若上一次操作已完成，则继续擦除该页 */
      FLASH->CR2|= CR_PER_Set;
      FLASH->AR2 = Page_Address; 
      FLASH->CR2|= CR_STRT_Set;
    
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank2Operation(EraseTimeout);
      
      /* 清除 PER 位（关闭页擦除模式）*/
      FLASH->CR2 &= CR_PER_Reset;
    }
  }
#else
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(EraseTimeout);
  
  if(status == FLASH_COMPLETE)
  { 
    /* 若上一次操作已完成，则继续擦除该页 */
    FLASH->CR|= CR_PER_Set;
    FLASH->AR = Page_Address; 
    FLASH->CR|= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(EraseTimeout);
    
    /* 清除 PER 位（关闭页擦除模式）*/
    FLASH->CR &= CR_PER_Reset;
  }
#endif /* MH32F10X_XL */

  /* 返回擦除操作的状态 */
  return status;
}

/**
  * @brief  Erases all FLASH pages.
  *         【中文】擦除全部 Flash 页（即整片擦除）。
  *         操作流程：等待完成 → 置 MER 位 → 置 STRT 启动 → 等待完成 → 清 MER 位。
  *         在 XL 型号上会依次擦除 Bank1 和 Bank2。
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_EraseAllPages(void)
{
  FLASH_Status status = FLASH_COMPLETE;

#ifdef MH32F10X_XL
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastBank1Operation(EraseTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续全片擦除 */
     FLASH->CR |= CR_MER_Set;
     FLASH->CR |= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank1Operation(EraseTimeout);
    
    /* 清除 MER 位（关闭全片擦除模式）*/
    FLASH->CR &= CR_MER_Reset;
  }    
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续全片擦除 */
     FLASH->CR2 |= CR_MER_Set;
     FLASH->CR2 |= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank2Operation(EraseTimeout);
    
    /* 清除 MER 位（关闭全片擦除模式）*/
    FLASH->CR2 &= CR_MER_Reset;
  }
#else
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(EraseTimeout);
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续全片擦除 */
     FLASH->CR |= CR_MER_Set;
     FLASH->CR |= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(EraseTimeout);

    /* 清除 MER 位（关闭全片擦除模式）*/
    FLASH->CR &= CR_MER_Reset;
  }
#endif /* MH32F10X_XL */

  /* 返回擦除操作的状态 */
  return status;
}

/**
  * @brief  Erases all Bank1 FLASH pages.
  *         【中文】仅擦除 Bank1 的全部页。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices this function erases all Bank1 pages.
  *         - For all other devices it erases all Bank1 pages and it is equivalent 
  *           to FLASH_EraseAllPages function.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_EraseAllBank1Pages(void)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastBank1Operation(EraseTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续全片擦除 */
     FLASH->CR |= CR_MER_Set;
     FLASH->CR |= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank1Operation(EraseTimeout);
	  
    /* 清除 MER 位（关闭全片擦除模式）*/
    FLASH->CR &= CR_MER_Reset;
  }    
  /* 返回擦除操作的状态 */
  return status;
}

#ifdef MH32F10X_XL
/**
  * @brief  Erases all Bank2 FLASH pages.
  *         【中文】仅擦除 Bank2 的全部页（仅 XL 大容量型号存在）。
  * @note   This function can be used only for MH32F10X_XL density devices.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_EraseAllBank2Pages(void)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastBank2Operation(EraseTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续全片擦除 */
     FLASH->CR2 |= CR_MER_Set;
     FLASH->CR2 |= CR_STRT_Set;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank2Operation(EraseTimeout);

    /* 清除 MER 位（关闭全片擦除模式）*/
    FLASH->CR2 &= CR_MER_Reset;
  }    
  /* 返回擦除操作的状态 */
  return status;
}
#endif /* MH32F10X_XL */

/**
  * @brief  Erases the FLASH option bytes.
  *         【中文】擦除 Flash 选项字节（Option Bytes）。
  *         注意：本函数会擦除除「读保护(RDP)」以外的所有选项字节，
  *         即原有的用户选项/写保护等会被恢复为默认值，调用前需留意。
  *         操作顺序：等待完成 → 解锁选项字节(写 OPTKEYR) → 置 OPTER+STRT 擦除 →
  *         等待 → 清 OPTER → 置 OPTPG 把 RDP 恢复为原来的值（保留/解除读保护）→ 等待 → 清 OPTPG。
  * @note   This functions erases all option bytes except the Read protection (RDP). 
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_EraseOptionBytes(void)
{
  uint16_t rdptmp = RDP_Key;

  FLASH_Status status = FLASH_COMPLETE;

  /* 读取当前读保护选项字节的实际值 */ 
  /* 先读取当前读保护状态：若已开启读保护，则擦除后临时用 0x00 表示“保持保护”，
     否则用 RDP_Key(0x00A5) 表示“解除保护”，以便擦除后把 RDP 恢复成原值 */
  if(FLASH_GetReadOutProtectionStatus() != RESET)
  {
    rdptmp = 0x00;  
  }

  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(EraseTimeout);
  if(status == FLASH_COMPLETE)
  {
    /* 解锁「小信息块」(选项字节区)编程 */
    /* 解锁选项字节编程（写密钥序列） */
    FLASH->OPTKEYR = FLASH_KEY1;
    FLASH->OPTKEYR = FLASH_KEY2;
    
    /* 若上一次操作已完成，则继续擦除选项字节 */
    /* 置 OPTER+STRT 启动选项字节擦除 */
    FLASH->CR |= CR_OPTER_Set;
    FLASH->CR |= CR_STRT_Set;
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(EraseTimeout);
    
    if(status == FLASH_COMPLETE)
    {
      /* 若擦除操作已完成，清除 OPTER 位 */
      FLASH->CR &= CR_OPTER_Reset;
       
      /* 使能选项字节编程操作（置 OPTPG 位）*/
      /* 进入选项字节编程模式 */
      FLASH->CR |= CR_OPTPG_Set;
      /* 将 RDP 恢复为擦除前记录的原值 */
      /* 把 RDP 恢复为擦除前记录的值（保持原来的读保护状态） */
      OB->RDP = (uint16_t)rdptmp; 
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
 
      if(status != FLASH_TIMEOUT)
      {
        /* if the program operation is completed, disable the OPTPG Bit */
        FLASH->CR &= CR_OPTPG_Reset;
      }
    }
    else
    {
      if (status != FLASH_TIMEOUT)
      {
        /* 清除 OPTPG 位（关闭选项字节编程模式）*/
        FLASH->CR &= CR_OPTPG_Reset;
      }
    }  
  }
  /* 返回擦除状态 */
  
  return status;
}

/**
  * @brief  Programs a word at a specified address.
  *         【中文】在指定地址编程一个 32 位字(Word)。
  *         由于 Flash 以 16 位半字为最小编程单位，这里分两次写入：
  *         先写低 16 位，再写高 16 位（地址 +2）。
  *         在 XL 型号上，若地址跨越 Bank1/Bank2 边界，会分别用 Bank1/Bank2 的
  *         寄存器完成两次半字写入。
  * @note   This function can be used for all MH32F10x devices.
  * @param  Address: specifies the address to be programmed.
  *         【中文】编程起始地址（建议为偶地址/半字对齐）。
  * @param  Data: specifies the data to be programmed.
  *         【中文】欲写入的 32 位数据。
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT. 
  */
FLASH_Status FLASH_ProgramWord(uint32_t Address, uint32_t Data)
{
  FLASH_Status status = FLASH_COMPLETE;
  __IO uint32_t tmp = 0;

  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_ADDRESS(Address));

#ifdef MH32F10X_XL
  if(Address < FLASH_BANK1_END_ADDRESS - 2)
  { 
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank1Operation(ProgramTimeout); 
    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新的第一个半字 */
      FLASH->CR |= CR_PG_Set;
  
      *(__IO uint16_t*)Address = (uint16_t)Data;
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
 
      if(status == FLASH_COMPLETE)
      {
        /* 若上一次操作已完成，则继续编程新的第二个半字 */
        tmp = Address + 2;

        *(__IO uint16_t*) tmp = Data >> 16;
    
        /* 等待上一次操作完成 */
        status = FLASH_WaitForLastOperation(ProgramTimeout);
        
        /* 清除 PG 位（关闭编程模式）*/
        FLASH->CR &= CR_PG_Reset;
      }
      else
      {
        /* 清除 PG 位（关闭编程模式）*/
        FLASH->CR &= CR_PG_Reset;
       }
    }
  }
  else if(Address == (FLASH_BANK1_END_ADDRESS - 1))
  {
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank1Operation(ProgramTimeout);

    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新的第一个半字 */
      FLASH->CR |= CR_PG_Set;
  
      *(__IO uint16_t*)Address = (uint16_t)Data;

      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank1Operation(ProgramTimeout);
      
	  /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR &= CR_PG_Reset;
    }
    else
    {
      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR &= CR_PG_Reset;
    }

    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank2Operation(ProgramTimeout);

    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新的第二个半字 */
      FLASH->CR2 |= CR_PG_Set;
      tmp = Address + 2;

      *(__IO uint16_t*) tmp = Data >> 16;
    
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank2Operation(ProgramTimeout);
        
      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR2 &= CR_PG_Reset;
    }
    else
    {
      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR2 &= CR_PG_Reset;
    }
  }
  else
  {
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastBank2Operation(ProgramTimeout);

    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新的第一个半字 */
      FLASH->CR2 |= CR_PG_Set;
  
      *(__IO uint16_t*)Address = (uint16_t)Data;
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank2Operation(ProgramTimeout);
 
      if(status == FLASH_COMPLETE)
      {
        /* 若上一次操作已完成，则继续编程新的第二个半字 */
        tmp = Address + 2;

        *(__IO uint16_t*) tmp = Data >> 16;
    
        /* 等待上一次操作完成 */
        status = FLASH_WaitForLastBank2Operation(ProgramTimeout);
        
        /* 清除 PG 位（关闭编程模式）*/
        FLASH->CR2 &= CR_PG_Reset;
      }
      else
      {
        /* 清除 PG 位（关闭编程模式）*/
        FLASH->CR2 &= CR_PG_Reset;
      }
    }
  }
#else
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续编程新的第一个半字 */
    FLASH->CR |= CR_PG_Set;
  
    *(__IO uint16_t*)Address = (uint16_t)Data;
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(ProgramTimeout);
 
    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新的第二个半字 */
      tmp = Address + 2;

      *(__IO uint16_t*) tmp = Data >> 16;
    
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
        
      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR &= CR_PG_Reset;
    }
    else
    {
      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR &= CR_PG_Reset;
    }
  }         
#endif /* MH32F10X_XL */
   
  /* 返回编程操作的状态 */
  return status;
}

/**
  * @brief  Programs a half word at a specified address.
  *         【中文】在指定地址编程一个 16 位半字(HalfWord)——Flash 的最小可编程单位。
  *         操作流程：等待完成 → 置 PG 位 → 写入 16 位数据到目标地址 → 等待完成 → 清 PG 位。
  *         在 XL 型号上按地址落在 Bank1 还是 Bank2 分别操作对应寄存器。
  * @note   This function can be used for all MH32F10x devices.
  * @param  Address: specifies the address to be programmed.
  *         【中文】编程地址（应为偶地址，即半字对齐）。
  * @param  Data: specifies the data to be programmed.
  *         【中文】欲写入的 16 位数据。
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT. 
  */
FLASH_Status FLASH_ProgramHalfWord(uint32_t Address, uint16_t Data)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_ADDRESS(Address));

#ifdef MH32F10X_XL
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(Address < FLASH_BANK1_END_ADDRESS)
  {
    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新数据 */
      FLASH->CR |= CR_PG_Set;
  
      *(__IO uint16_t*)Address = Data;
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank1Operation(ProgramTimeout);

      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR &= CR_PG_Reset;
    }
  }
  else
  {
    if(status == FLASH_COMPLETE)
    {
      /* 若上一次操作已完成，则继续编程新数据 */
      FLASH->CR2 |= CR_PG_Set;
  
      *(__IO uint16_t*)Address = Data;
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastBank2Operation(ProgramTimeout);

      /* 清除 PG 位（关闭编程模式）*/
      FLASH->CR2 &= CR_PG_Reset;
    }
  }
#else
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 若上一次操作已完成，则继续编程新数据 */
    FLASH->CR |= CR_PG_Set;
  
    *(__IO uint16_t*)Address = Data;
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(ProgramTimeout);
    
    /* 清除 PG 位（关闭编程模式）*/
    FLASH->CR &= CR_PG_Reset;
  } 
#endif  /* MH32F10X_XL */
  
  /* 返回编程操作的状态 */
  return status;
}

/**
  * @brief  Programs a half word at a specified Option Byte Data address.
  *         【中文】在指定的「选项字节数据地址」编程一个半字。
  *         合法地址为 0x1FFFF804 或 0x1FFFF806（选项字节数据区）。
  *         操作前需先解锁选项字节(写 OPTKEYR 密钥)，并置 OPTPG 位。
  * @note   This function can be used for all MH32F10x devices.
  * @param  Address: specifies the address to be programmed.
  *   This parameter can be 0x1FFFF804 or 0x1FFFF806. 
  * @param  Data: specifies the data to be programmed.
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT. 
  */
FLASH_Status FLASH_ProgramOptionByteData(uint32_t Address, uint8_t Data)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_OB_DATA_ADDRESS(Address));
  status = FLASH_WaitForLastOperation(ProgramTimeout);

  if(status == FLASH_COMPLETE)
  {
    /* 解锁「小信息块」(选项字节区)编程 */
    /* 解锁选项字节编程区 */
    FLASH->OPTKEYR = FLASH_KEY1;
    FLASH->OPTKEYR = FLASH_KEY2;
    /* 使能选项字节编程操作 */
    FLASH->CR |= CR_OPTPG_Set; 
    *(__IO uint16_t*)Address = Data;
    
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(ProgramTimeout);
    if(status != FLASH_TIMEOUT)
    {
      /* if the program operation is completed, disable the OPTPG Bit */
      FLASH->CR &= CR_OPTPG_Reset;
    }
  }
  /* 返回选项字节数据编程的状态 */
  return status;
}

/**
  * @brief  Write protects the desired pages
  *         【中文】对指定的若干页开启写保护(WRP)。
  *         写保护以「页组」为单位（每 4 页或若干页一组，对应 WRP0~WRP3 四个字节）。
  *         入参 FLASH_Pages 是「需要保护的页组位图」；函数内部取反后，把为 0 的位
  *         写入对应 WRPx 选项字节（WRP 位为 0 表示受保护，为 1 表示不保护）。
  * @note   This function can be used for all MH32F10x devices.
  * @param  FLASH_Pages: specifies the address of the pages to be write protected.
  *   This parameter can be:
  *     @arg For @b MH32_Low-density_devices: value between FLASH_WRProt_Pages0to3 and FLASH_WRProt_Pages28to31  
  *     @arg For @b MH32_Medium-density_devices: value between FLASH_WRProt_Pages0to3
  *       and FLASH_WRProt_Pages124to127
  *     @arg For @b MM32_High-density_devices: value between FLASH_WRProt_Pages0to1 and
  *       FLASH_WRProt_Pages60to61 or FLASH_WRProt_Pages62to255
  *     @arg For @b MH32_Connectivity_line_devices: value between FLASH_WRProt_Pages0to1 and
  *       FLASH_WRProt_Pages60to61 or FLASH_WRProt_Pages62to127    
  *     @arg For @b MH32_XL-density_devices: value between FLASH_WRProt_Pages0to1 and
  *       FLASH_WRProt_Pages60to61 or FLASH_WRProt_Pages62to511
  *     @arg FLASH_WRProt_AllPages
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_EnableWriteProtection(uint32_t FLASH_Pages)
{
  uint16_t WRP0_Data = 0xFFFF, WRP1_Data = 0xFFFF, WRP2_Data = 0xFFFF, WRP3_Data = 0xFFFF;
  
  FLASH_Status status = FLASH_COMPLETE;
  
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_WRPROT_PAGE(FLASH_Pages));
  
  /* 取反：入参为“需保护=1”，而 WRP 选项字节是“保护=0”，故先取反得到待写入值 */
  FLASH_Pages = (uint32_t)(~FLASH_Pages);
  /* 按字节拆分到四个 WRP 数据（对应 WRP0~WRP3 四个选项字节） */
  WRP0_Data = (uint16_t)(FLASH_Pages & WRP0_Mask);
  WRP1_Data = (uint16_t)((FLASH_Pages & WRP1_Mask) >> 8);
  WRP2_Data = (uint16_t)((FLASH_Pages & WRP2_Mask) >> 16);
  WRP3_Data = (uint16_t)((FLASH_Pages & WRP3_Mask) >> 24);
  
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(status == FLASH_COMPLETE)
  {
    /* 解锁「小信息块」(选项字节区)编程 */
    /* 解锁选项字节区 */
    FLASH->OPTKEYR = FLASH_KEY1;
    FLASH->OPTKEYR = FLASH_KEY2;
    FLASH->CR |= CR_OPTPG_Set;
    /* 只有该字节非 0xFF（即有页需要保护）时才写入对应 WRPx */
    if(WRP0_Data != 0xFF)
    {
      OB->WRP0 = WRP0_Data;
      
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
    }
    if((status == FLASH_COMPLETE) && (WRP1_Data != 0xFF))
    {
      OB->WRP1 = WRP1_Data;
      
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
    }
    if((status == FLASH_COMPLETE) && (WRP2_Data != 0xFF))
    {
      OB->WRP2 = WRP2_Data;
      
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
    }
    
    if((status == FLASH_COMPLETE)&& (WRP3_Data != 0xFF))
    {
      OB->WRP3 = WRP3_Data;
     
      /* 等待上一次操作完成 */
      status = FLASH_WaitForLastOperation(ProgramTimeout);
    }
          
    if(status != FLASH_TIMEOUT)
    {
      /* if the program operation is completed, disable the OPTPG Bit */
      FLASH->CR &= CR_OPTPG_Reset;
    }
  } 
  /* 返回写保护操作的状态 */
  return status;       
}

/**
  * @brief  Enables or disables the read out protection.
  *         【中文】开启或关闭读保护(RDP, Read Out Protection)，即防止通过调试接口
  *         读出 Flash 内容。
  *         重要：本函数会先擦除全部选项字节！若此前已配置过其它选项字节，调用后须重新配置。
  *         操作顺序：等待完成 → 解锁选项字节 → 置 OPTER+STRT 擦除 → 等待 → 清 OPTER →
  *         置 OPTPG → 写入 RDP（Enable=0x00 表示开启保护；Disable=RDP_Key 0x00A5 表示解除）。
  * @note   If the user has already programmed the other option bytes before calling 
  *   this function, he must re-program them since this function erases all option bytes.
  * @note   This function can be used for all MH32F10x devices.
  * @param  Newstate: new state of the ReadOut Protection.
  *   This parameter can be: ENABLE or DISABLE.
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_ReadOutProtection(FunctionalState NewState)
{
  FLASH_Status status = FLASH_COMPLETE;
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FUNCTIONAL_STATE(NewState));
  status = FLASH_WaitForLastOperation(EraseTimeout);
  if(status == FLASH_COMPLETE)
  {
    /* 解锁「小信息块」(选项字节区)编程 */
    FLASH->OPTKEYR = FLASH_KEY1;
    FLASH->OPTKEYR = FLASH_KEY2;
    FLASH->CR |= CR_OPTER_Set;
    FLASH->CR |= CR_STRT_Set;
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(EraseTimeout);
    if(status == FLASH_COMPLETE)
    {
      /* 若擦除操作已完成，清除 OPTER 位 */
      FLASH->CR &= CR_OPTER_Reset;
      /* 使能选项字节编程操作（置 OPTPG 位）*/
      FLASH->CR |= CR_OPTPG_Set; 
      if(NewState != DISABLE)
      {
        /* 开启读保护：把 RDP 写成 0x00（非 0x00A5 即视为保护生效） */
        OB->RDP = 0x00;
      }
      else
      {
        /* 解除读保护：写入密钥 0x00A5，并清掉写保护错误标志 */
        OB->RDP = RDP_Key; 
		FLASH->SR &= FLASH_FLAG_WRPRTERR;
      }	  

      /* 等待上一次操作完成 */
	  status = FLASH_WaitForLastOperation(ProgramTimeout); 
    
      if(status != FLASH_TIMEOUT)
      {
        /* if the program operation is completed, disable the OPTPG Bit */
        FLASH->CR &= CR_OPTPG_Reset;
      }
    }
    else 
    {
      if(status != FLASH_TIMEOUT)
      {
        /* 清除 OPTER 位（关闭选项字节擦除模式）*/
        FLASH->CR &= CR_OPTER_Reset;
      }
    }
  }

  
  /* 返回保护操作的状态 */
  return status;       
}

/**
  * @brief  Programs the FLASH User Option Byte: IWDG_SW / RST_STOP / RST_STDBY.
  *         【中文】配置 Flash 用户选项字节：
  *           - IWDG_SW：独立看门狗由软件还是硬件驱动；
  *           - RST_STOP：进入 STOP 模式时是否产生复位；
  *           - RST_STDBY：进入 STANDBY 模式时是否产生复位。
  *         三个选项合并写入 USER 选项字节（低 3 位有效，其余位补 0xF8 保留）。
  * @note   This function can be used for all MH32F10x devices.
  * @param  OB_IWDG: Selects the IWDG mode
  *   This parameter can be one of the following values:
  *     @arg OB_IWDG_SW: Software IWDG selected
  *     @arg OB_IWDG_HW: Hardware IWDG selected
  * @param  OB_STOP: Reset event when entering STOP mode.
  *   This parameter can be one of the following values:
  *     @arg OB_STOP_NoRST: No reset generated when entering in STOP
  *     @arg OB_STOP_RST: Reset generated when entering in STOP
  * @param  OB_STDBY: Reset event when entering Standby mode.
  *   This parameter can be one of the following values:
  *     @arg OB_STDBY_NoRST: No reset generated when entering in STANDBY
  *     @arg OB_STDBY_RST: Reset generated when entering in STANDBY
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG, 
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_UserOptionByteConfig(uint16_t OB_IWDG, uint16_t OB_STOP, uint16_t OB_STDBY)
{
  FLASH_Status status = FLASH_COMPLETE; 

  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_OB_IWDG_SOURCE(OB_IWDG));
  assert_param(IS_OB_STOP_SOURCE(OB_STOP));
  assert_param(IS_OB_STDBY_SOURCE(OB_STDBY));

  /* 解锁「小信息块」(选项字节区)编程 */
  FLASH->OPTKEYR = FLASH_KEY1;
  FLASH->OPTKEYR = FLASH_KEY2;
  
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(status == FLASH_COMPLETE)
  {  
    /* 使能选项字节编程操作（置 OPTPG 位）*/
    FLASH->CR |= CR_OPTPG_Set; 
           
    /* 合并三个选项位，并把 bit3~bit7 固定为 1（保留位），写入 USER 选项字节 */
    OB->USER = OB_IWDG | (uint16_t)(OB_STOP | (uint16_t)(OB_STDBY | ((uint16_t)0xF8))); 
  
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(ProgramTimeout);
    if(status != FLASH_TIMEOUT)
    {
      /* if the program operation is completed, disable the OPTPG Bit */
      FLASH->CR &= CR_OPTPG_Reset;
    }
  }    
  /* 返回选项字节编程的状态 */
  return status;
}

#ifdef MH32F10X_XL
/**
  * @brief  Configures to boot from Bank1 or Bank2.  
  *         【中文】配置芯片复位后从 Bank1 还是 Bank2 启动（仅 XL 大容量型号）。
  *         通过改写 USER 选项字节中的 BFB2 位实现：
  *           - BFB2=1：从 Bank2 启动（若 Bank2 无效则回退 Bank1）；
  *           - BFB2=0：从 Bank1 启动（默认）。
  *         具体由各自 Bank 基地址处的栈指针初值是否有效来判定哪个 Bank 是“有效”的。
  * @note   This function can be used only for MH32F10x_XL density devices.
  * @param  FLASH_BOOT: select the FLASH Bank to boot from.
  *   This parameter can be one of the following values:
  *     @arg FLASH_BOOT_Bank1: At startup, if boot pins are set in boot from user Flash
  *        position and this parameter is selected the device will boot from Bank1(Default).
  *     @arg FLASH_BOOT_Bank2: At startup, if boot pins are set in boot from user Flash
  *        position and this parameter is selected the device will boot from Bank2 or Bank1,
  *        depending on the activation of the bank. The active banks are checked in
  *        the following order: Bank2, followed by Bank1.
  *        The active bank is recognized by the value programmed at the base address
  *        of the respective bank (corresponding to the initial stack pointer value
  *        in the interrupt vector table).
  *        For more information, please refer to AN2606 from www.st.com.    
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG, 
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_BootConfig(uint16_t FLASH_BOOT)
{ 
  FLASH_Status status = FLASH_COMPLETE; 
  assert_param(IS_FLASH_BOOT(FLASH_BOOT));
  /* 解锁「小信息块」(选项字节区)编程 */
  FLASH->OPTKEYR = FLASH_KEY1;
  FLASH->OPTKEYR = FLASH_KEY2;
  
  /* 等待上一次操作完成 */
  status = FLASH_WaitForLastOperation(ProgramTimeout);
  
  if(status == FLASH_COMPLETE)
  {  
    /* 使能选项字节编程操作（置 OPTPG 位）*/
    FLASH->CR |= CR_OPTPG_Set; 

    if(FLASH_BOOT == FLASH_BOOT_Bank1)
    {
      /* 从 Bank1 启动：置位 BFB2 */
      OB->USER |= OB_USER_BFB2;
    }
    else
    {
      /* 从 Bank2 启动：清除 BFB2 */
      OB->USER &= (uint16_t)(~(uint16_t)(OB_USER_BFB2));
    }
    /* 等待上一次操作完成 */
    status = FLASH_WaitForLastOperation(ProgramTimeout);
    if(status != FLASH_TIMEOUT)
    {
      /* if the program operation is completed, disable the OPTPG Bit */
      FLASH->CR &= CR_OPTPG_Reset;
    }
  }    
  /* 返回选项字节编程的状态 */
  return status;
}
#endif /* MH32F10X_XL */

/**
  * @brief  Returns the FLASH User Option Bytes values.
  *         【中文】返回用户选项字节的值（IWDG_SW / RST_STOP / RST_STDBY）。
  *         数据取自 OBR 寄存器，user 选项位位于 bit2~bit4，故右移 2 位。
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval The FLASH User Option Bytes values:IWDG_SW(Bit0), RST_STOP(Bit1)
  *         and RST_STDBY(Bit2).
  */
uint32_t FLASH_GetUserOptionByte(void)
{
  /* 返回用户选项字节 */
  return (uint32_t)(FLASH->OBR >> 2);
}

/**
  * @brief  Returns the FLASH Write Protection Option Bytes Register value.
  *         【中文】返回写保护选项字节寄存器(WRPR)的值，反映各页组的写保护状态。
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval The FLASH Write Protection  Option Bytes Register value
  */
uint32_t FLASH_GetWriteProtectionOptionByte(void)
{
  /* 返回 Flash 写保护寄存器的值 */
  return (uint32_t)(FLASH->WRPR);
}

/**
  * @brief  Checks whether the FLASH Read Out Protection Status is set or not.
  *         【中文】查询读保护(RDP)是否已开启。
  *         读取 OBR 寄存器中的 RDPRT 位：为 1 表示处于读保护状态。
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval FLASH ReadOut Protection Status(SET or RESET)
  */
FlagStatus FLASH_GetReadOutProtectionStatus(void)
{
  FlagStatus readoutstatus = RESET;
  if ((FLASH->OBR & RDPRT_Mask) != (uint32_t)RESET)
  {
    readoutstatus = SET;
  }
  else
  {
    readoutstatus = RESET;
  }
  return readoutstatus;
}

/**
  * @brief  Checks whether the FLASH Prefetch Buffer status is set or not.
  *         【中文】查询预取缓冲是否已使能（PRFTBS 状态位）。
  * @note   This function can be used for all MH32F10x devices.
  * @param  None
  * @retval FLASH Prefetch Buffer Status (SET or RESET).
  */
FlagStatus FLASH_GetPrefetchBufferStatus(void)
{
  FlagStatus bitstatus = RESET;
  
  if ((FLASH->ACR & ACR_PRFTBS_Mask) != (uint32_t)RESET)
  {
    bitstatus = SET;
  }
  else
  {
    bitstatus = RESET;
  }
  /* 返回预取缓冲状态的新值（SET 或 RESET）*/
  return bitstatus; 
}

/**
  * @brief  Enables or disables the specified FLASH interrupts.
  *         【中文】使能或禁止指定的 Flash 中断（错误中断 / 操作完成中断）。
  *         在 XL 型号上，用 FLASH_IT 的最高位(bit31)区分操作 Bank1 还是 Bank2：
  *           - bit31=1：操作 CR2/SR2（Bank2）；
  *           - bit31=0：操作 CR/SR（Bank1）。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices, enables or disables the specified FLASH interrupts
  *              for Bank1 and Bank2.
  *         - For other devices it enables or disables the specified FLASH interrupts for Bank1.
  * @param  FLASH_IT: specifies the FLASH interrupt sources to be enabled or disabled.
  *   This parameter can be any combination of the following values:
  *     @arg FLASH_IT_ERROR: FLASH Error Interrupt
  *     @arg FLASH_IT_EOP: FLASH end of operation Interrupt
  * @param  NewState: new state of the specified Flash interrupts.
  *   This parameter can be: ENABLE or DISABLE.      
  * @retval None 
  */
void FLASH_ITConfig(uint32_t FLASH_IT, FunctionalState NewState)
{
#ifdef MH32F10X_XL
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_IT(FLASH_IT)); 
  assert_param(IS_FUNCTIONAL_STATE(NewState));

  if((FLASH_IT & 0x80000000) != 0x0)
  {
    if(NewState != DISABLE)
    {
      /* 使能中断源 */
      /* Bank2：屏蔽掉最高位后写入 CR2 使能中断 */
      FLASH->CR2 |= (FLASH_IT & 0x7FFFFFFF);
    }
    else
    {
      /* 禁止中断源 */
      FLASH->CR2 &= ~(uint32_t)(FLASH_IT & 0x7FFFFFFF);
    }
  }
  else
  {
    if(NewState != DISABLE)
    {
      /* 使能中断源 */
      FLASH->CR |= FLASH_IT;
    }
    else
    {
      /* 禁止中断源 */
      FLASH->CR &= ~(uint32_t)FLASH_IT;
    }
  }
#else
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_IT(FLASH_IT)); 
  assert_param(IS_FUNCTIONAL_STATE(NewState));

  if(NewState != DISABLE)
  {
    /* 使能中断源 */
    FLASH->CR |= FLASH_IT;
  }
  else
  {
    /* 禁止中断源 */
    FLASH->CR &= ~(uint32_t)FLASH_IT;
  }
#endif /* MH32F10X_XL */
}

/**
  * @brief  Checks whether the specified FLASH flag is set or not.
  *         【中文】查询指定 Flash 标志位是否置位（BSY 忙 / 编程错误 / 写保护错误 / 操作完成 / 选项字节错误）。
  *         在 XL 型号上：OPTERR 来自 OBR 寄存器；其余标志用 FLASH_IT 的最高位区分查询 Bank1(SR)
  *         还是 Bank2(SR2)。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices, this function checks whether the specified 
  *           Bank1 or Bank2 flag is set or not.
  *         - For other devices, it checks whether the specified Bank1 flag is 
  *           set or not.
  * @param  FLASH_FLAG: specifies the FLASH flag to check.
  *   This parameter can be one of the following values:
  *     @arg FLASH_FLAG_BSY: FLASH Busy flag           
  *     @arg FLASH_FLAG_PGERR: FLASH Program error flag       
  *     @arg FLASH_FLAG_WRPRTERR: FLASH Write protected error flag      
  *     @arg FLASH_FLAG_EOP: FLASH End of Operation flag           
  *     @arg FLASH_FLAG_OPTERR:  FLASH Option Byte error flag     
  * @retval The new state of FLASH_FLAG (SET or RESET).
  */
FlagStatus FLASH_GetFlagStatus(uint32_t FLASH_FLAG)
{
  FlagStatus bitstatus = RESET;

#ifdef MH32F10X_XL
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_GET_FLAG(FLASH_FLAG)) ;
  if(FLASH_FLAG == FLASH_FLAG_OPTERR) 
  {
    if((FLASH->OBR & FLASH_FLAG_OPTERR) != (uint32_t)RESET)
    {
      bitstatus = SET;
    }
    else
    {
      bitstatus = RESET;
    }
  }
  else
  {
    if((FLASH_FLAG & 0x80000000) != 0x0)
    {
      if((FLASH->SR2 & FLASH_FLAG) != (uint32_t)RESET)
      {
        bitstatus = SET;
      }
      else
      {
        bitstatus = RESET;
      }
    }
    else
    {
      if((FLASH->SR & FLASH_FLAG) != (uint32_t)RESET)
      {
        bitstatus = SET;
      }
      else
      {
        bitstatus = RESET;
      }
    }
  }
#else
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_GET_FLAG(FLASH_FLAG)) ;
  if(FLASH_FLAG == FLASH_FLAG_OPTERR) 
  {
    if((FLASH->OBR & FLASH_FLAG_OPTERR) != (uint32_t)RESET)
    {
      bitstatus = SET;
    }
    else
    {
      bitstatus = RESET;
    }
  }
  else
  {
   if((FLASH->SR & FLASH_FLAG) != (uint32_t)RESET)
    {
      bitstatus = SET;
    }
    else
    {
      bitstatus = RESET;
    }
  }
#endif /* MH32F10X_XL */

  /* Return the new state of FLASH_FLAG (SET or RESET) */
  return bitstatus;
}

/**
  * @brief  Clears the FLASH's pending flags.
  *         【中文】清除 Flash 的待处理标志位（PGERR / WRPRTERR / EOP）。
  *         对状态寄存器 SR 写 1 即清除对应位（XL 型号按最高位区分清 Bank1 还是 Bank2）。
  * @note   This function can be used for all MH32F10x devices.
  *         - For MH32F10X_XL devices, this function clears Bank1 or Bank2’s pending flags
  *         - For other devices, it clears Bank1’s pending flags.
  * @param  FLASH_FLAG: specifies the FLASH flags to clear.
  *   This parameter can be any combination of the following values:         
  *     @arg FLASH_FLAG_PGERR: FLASH Program error flag       
  *     @arg FLASH_FLAG_WRPRTERR: FLASH Write protected error flag      
  *     @arg FLASH_FLAG_EOP: FLASH End of Operation flag           
  * @retval None
  */
void FLASH_ClearFlag(uint32_t FLASH_FLAG)
{
#ifdef MH32F10X_XL
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_CLEAR_FLAG(FLASH_FLAG)) ;

  if((FLASH_FLAG & 0x80000000) != 0x0)
  {
    /* 清除标志位 */
    FLASH->SR2 = FLASH_FLAG;
  }
  else
  {
    /* 清除标志位 */
    FLASH->SR = FLASH_FLAG;
  }  

#else
  /* 检查入口参数合法性（assert_param 断言）*/
  assert_param(IS_FLASH_CLEAR_FLAG(FLASH_FLAG)) ;
  
  /* 清除标志位 */
  FLASH->SR = FLASH_FLAG;
#endif /* MH32F10X_XL */
}

/**
  * @brief  Returns the FLASH Status.
  *         【中文】返回 Flash 当前状态：忙(BUSY) / 编程错误(ERROR_PG) /
  *         写保护错误(ERROR_WRP) / 完成(COMPLETE)。等价于 FLASH_GetBank1Status()。
  * @note   This function can be used for all MH32F10x devices, it is equivalent
  *         to FLASH_GetBank1Status function.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_BUSY, FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP or FLASH_COMPLETE
  */
FLASH_Status FLASH_GetStatus(void)
{
  FLASH_Status flashstatus = FLASH_COMPLETE;
  
  if((FLASH->SR & FLASH_FLAG_BSY) == FLASH_FLAG_BSY) 
  {
    flashstatus = FLASH_BUSY;
  }
  else 
  {  
    if((FLASH->SR & FLASH_FLAG_PGERR) != 0)
    { 
      flashstatus = FLASH_ERROR_PG;
    }
    else 
    {
      if((FLASH->SR & FLASH_FLAG_WRPRTERR) != 0 )
      {
        flashstatus = FLASH_ERROR_WRP;
      }
      else
      {
        flashstatus = FLASH_COMPLETE;
      }
    }
  }
  /* 返回 Flash 状态 */
  return flashstatus;
}

/**
  * @brief  Returns the FLASH Bank1 Status.
  *         【中文】返回 Bank1 的 Flash 状态，同 FLASH_GetStatus()。
  * @note   This function can be used for all MH32F10x devices, it is equivalent
  *         to FLASH_GetStatus function.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_BUSY, FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP or FLASH_COMPLETE
  */
FLASH_Status FLASH_GetBank1Status(void)
{
  FLASH_Status flashstatus = FLASH_COMPLETE;
  
  if((FLASH->SR & FLASH_FLAG_BANK1_BSY) == FLASH_FLAG_BSY) 
  {
    flashstatus = FLASH_BUSY;
  }
  else 
  {  
    if((FLASH->SR & FLASH_FLAG_BANK1_PGERR) != 0)
    { 
      flashstatus = FLASH_ERROR_PG;
    }
    else 
    {
      if((FLASH->SR & FLASH_FLAG_BANK1_WRPRTERR) != 0 )
      {
        flashstatus = FLASH_ERROR_WRP;
      }
      else
      {
        flashstatus = FLASH_COMPLETE;
      }
    }
  }
  /* 返回 Flash 状态 */
  return flashstatus;
}

#ifdef MH32F10X_XL
/**
  * @brief  Returns the FLASH Bank2 Status.
  *         【中文】返回 Bank2 的 Flash 状态（仅 XL 大容量型号）。
  * @note   This function can be used for MH32F10x_XL density devices.
  * @param  None
  * @retval FLASH Status: The returned value can be: FLASH_BUSY, FLASH_ERROR_PG,
  *        FLASH_ERROR_WRP or FLASH_COMPLETE
  */
FLASH_Status FLASH_GetBank2Status(void)
{
  FLASH_Status flashstatus = FLASH_COMPLETE;
  
  if((FLASH->SR2 & (FLASH_FLAG_BANK2_BSY & 0x7FFFFFFF)) == (FLASH_FLAG_BANK2_BSY & 0x7FFFFFFF)) 
  {
    flashstatus = FLASH_BUSY;
  }
  else 
  {  
    if((FLASH->SR2 & (FLASH_FLAG_BANK2_PGERR & 0x7FFFFFFF)) != 0)
    { 
      flashstatus = FLASH_ERROR_PG;
    }
    else 
    {
      if((FLASH->SR2 & (FLASH_FLAG_BANK2_WRPRTERR & 0x7FFFFFFF)) != 0 )
      {
        flashstatus = FLASH_ERROR_WRP;
      }
      else
      {
        flashstatus = FLASH_COMPLETE;
      }
    }
  }
  /* 返回 Flash 状态 */
  return flashstatus;
}
#endif /* MH32F10X_XL */
/**
  * @brief  Waits for a Flash operation to complete or a TIMEOUT to occur.
  *         【中文】等待上一次 Flash 操作完成，或超时返回。
  *         内部调用 FLASH_GetBank1Status() 轮询 BSY 忙标志，直到不忙或 Timeout 减到 0。
  *         超时时返回 FLASH_TIMEOUT。等价于 FLASH_WaitForLastBank1Operation()。
  * @note   This function can be used for all MH32F10x devices, 
  *         it is equivalent to FLASH_WaitForLastBank1Operation.
  *         - For MH32F10X_XL devices this function waits for a Bank1 Flash operation
  *           to complete or a TIMEOUT to occur.
  *         - For all other devices it waits for a Flash operation to complete 
  *           or a TIMEOUT to occur.
  * @param  Timeout: FLASH programming Timeout
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_WaitForLastOperation(uint32_t Timeout)
{ 
  FLASH_Status status = FLASH_COMPLETE;
   
  /* 查询 Flash 当前状态 */
  status = FLASH_GetBank1Status();
  /* 等待 Flash 操作完成，或发生超时 */
  while((status == FLASH_BUSY) && (Timeout != 0x00))
  {
    status = FLASH_GetBank1Status();
    Timeout--;
  }
  if(Timeout == 0x00)
  {
    status = FLASH_TIMEOUT;
  }
  /* 返回操作状态 */
  return status;
}

/**
  * @brief  Waits for a Flash operation on Bank1 to complete or a TIMEOUT to occur.
  *         【中文】等待 Bank1 上一次 Flash 操作完成或超时。等价于 FLASH_WaitForLastOperation()。
  * @note   This function can be used for all MH32F10x devices, 
  *         it is equivalent to FLASH_WaitForLastOperation.
  * @param  Timeout: FLASH programming Timeout
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_WaitForLastBank1Operation(uint32_t Timeout)
{ 
  FLASH_Status status = FLASH_COMPLETE;
   
  /* 查询 Flash 当前状态 */
  status = FLASH_GetBank1Status();
  /* 等待 Flash 操作完成，或发生超时 */
  while((status == FLASH_FLAG_BANK1_BSY) && (Timeout != 0x00))
  {
    status = FLASH_GetBank1Status();
    Timeout--;
  }
  if(Timeout == 0x00 )
  {
    status = FLASH_TIMEOUT;
  }
  /* 返回操作状态 */
  return status;
}

#ifdef MH32F10X_XL
/**
  * @brief  Waits for a Flash operation on Bank2 to complete or a TIMEOUT to occur.
  *         【中文】等待 Bank2 上一次 Flash 操作完成或超时（仅 XL 大容量型号）。
  * @note   This function can be used only for MH32F10x_XL density devices.
  * @param  Timeout: FLASH programming Timeout
  * @retval FLASH Status: The returned value can be: FLASH_ERROR_PG,
  *         FLASH_ERROR_WRP, FLASH_COMPLETE or FLASH_TIMEOUT.
  */
FLASH_Status FLASH_WaitForLastBank2Operation(uint32_t Timeout)
{ 
  FLASH_Status status = FLASH_COMPLETE;
   
  /* 查询 Flash 当前状态 */
  status = FLASH_GetBank2Status();
  /* 等待 Flash 操作完成，或发生超时 */
  while((status == (FLASH_FLAG_BANK2_BSY & 0x7FFFFFFF)) && (Timeout != 0x00))
  {
    status = FLASH_GetBank2Status();
    Timeout--;
  }
  if(Timeout == 0x00 )
  {
    status = FLASH_TIMEOUT;
  }
  /* 返回操作状态 */
  return status;
}
#endif /* MH32F10X_XL */

/**
  * @}
  */

/**
  * @}
  */

/**
  * @}
  */

/******************* (C) COPYRIGHT  MHSEMICONDUCTOR *****END OF FILE****/
