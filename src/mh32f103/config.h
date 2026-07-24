/*
 * @Author: 17688755391 64307907+17688755391@users.noreply.github.com
 * @Date: 2026-07-16 11:30:11
 * @LastEditors: 17688755391 64307907+17688755391@users.noreply.github.com
 * @LastEditTime: 2026-07-16 17:35:29
 * @FilePath: \Bootloader\src\mh32f103\config.h
 * @Description: 这是默认设置,请设置`customMade`, 打开koroFileHeader查看配置 进行设置: https://github.com/OBKoro1/koro1FileHeader/wiki/%E9%85%8D%E7%BD%AE
 */
/* MH32F103ACCT6 MSLM 引导加载程序 —— 板级配置(board configuration)头文件。 */

#ifndef CONFIG_H_INCLUDED
#define CONFIG_H_INCLUDED

/* ----------------------------------------------------------------------------
 * Flash 地址布局（所有地址均为内部 Flash 映射区，基址 0x08000000）。
 *   引导加载程序占用 Flash 前 16KB(0x08000000 ~ 0x08004000)；
 *   应用程序从 0x08004000 开始，到 0x08040000 结束（共 240KB 可用）。
 * --------------------------------------------------------------------------*/
/* 应用程序(App)加载基地址：引导加载程序之后的第一个扇区(16KB 偏移) */
#define APP_BASE_ADDRESS    0x08004000UL
/* Flash 物理末尾地址：256KB Flash 的顶端(0x08000000 + 0x40000) */
#define FLASH_END_ADDRESS   0x08040000UL
/* Flash 总容量覆盖值：256KB(0x40000)，用于覆盖库默认假设，确保容量计算正确 */
#define FLASH_SIZE_OVERRIDE 0x40000UL
/* Flash 页大小：MH32F103 每页 2KB(2048 字节)，擦除以页为单位 */
#define FLASH_PAGE_SIZE     2048UL      /* 2KB */

/* ----------------------------------------------------------------------------
 * DFU 能力开关（是否允许通过 DFU 接口上传/下载固件）。
 *   两处均置 1，表示 DFU 同时支持「下载(写固件)」与「上传(读固件)」。
 * --------------------------------------------------------------------------*/
#define DFU_UPLOAD_AVAILABLE 1
#define DFU_DOWNLOAD_AVAILABLE 1

/* ----------------------------------------------------------------------------
 * 板载外设特性开关（默认关闭，可由构建系统通过 -D 在命令行覆盖）。
 *   采用「#ifndef … #define … #endif」写法：若外部已定义(如 CMake 传入
 *   -DHAVE_LED=1)则沿用外部值，否则默认 0(不启用)。
 * --------------------------------------------------------------------------*/
#ifndef HAVE_LED
#define HAVE_LED 0                  /* 是否有状态 LED */
#endif

#ifndef HAVE_BUTTON
#define HAVE_BUTTON 0               /* 是否有「进入 Bootloader」用户按键 */
#endif

#ifndef HAVE_USB_PULLUP_CONTROL
#define HAVE_USB_PULLUP_CONTROL 0   /* 是否有独立可控的 USB D+ 上拉引脚 */
#endif

/* ----------------------------------------------------------------------------
 * UF2 家族 ID(Family ID)：用于 UF2 格式中标识本板卡所属芯片家族，
 *   主机端工具(如 uf2conv.py / 浏览器 WebUSB)据此匹配正确固件。
 *   0x5ee21072 为本 MSLM 板自定义/指定的家族标识。
 * --------------------------------------------------------------------------*/
#define UF2_FAMILY 0x5ee21072

/* ----------------------------------------------------------------------------
 * USB / UF2 大容量存储盘的标识字符串。
 *   先 #undef 再 #define，确保本板配置覆盖任何先前定义，最终值稳定生效。
 * --------------------------------------------------------------------------*/
#undef VOLUME_LABEL
#define VOLUME_LABEL "MSLM-DFU"                                  /* 引导盘卷标(显示名) */
#undef PRODUCT_NAME
#define PRODUCT_NAME "Vispek - Multi Spectral Liquid Meter"     /* USB 产品名 */
#undef BOARD_ID
#define BOARD_ID "MSLM-V1.0"                                     /* 板卡型号 ID */

/* 双击进入 Bootloader 开关：取消注释可启用「复位窗口内再次复位 = 进入 Bootloader」
 * 的检测机制(详见 target_mh32f103.c 的 target_get_force_bootloader)。
 * 当前处于注释状态(禁用)。 */
/* #define DOUBLE_TAP */

#endif
