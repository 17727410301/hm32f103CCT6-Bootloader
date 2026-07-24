/*
 * Copyright (c) 2016, Devan Lai
 *
 * Permission to use, copy, modify, and/or distribute this software
 * for any purpose with or without fee is hereby granted, provided
 * that the above copyright notice and this permission notice
 * appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
 * WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE
 * AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR
 * CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM
 * LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT,
 * NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <libopencm3/usb/usbd.h>   // 包含 libopencm3 的 USB 设备(USBD)框架头文件：提供 usbd_device 等类型与回调注册接口
#include "winusb.h"                 // 包含本模块的 WinUSB 头文件：声明兼容 ID 描述符结构体与 WINUSB_MS_VENDOR_CODE 等宏

#include "usb_conf.h"              // 包含 USB 板级配置头文件：提供本板 USB 相关宏定义与描述符尺寸常量

/* 定义并初始化一个 WinUSB 兼容 ID 描述符（Microsoft OS 描述符的一部分）。Windows 据此把该 USB 设备识别为 WinUSB 设备 */
static const struct winusb_compatible_id_descriptor winusb_wcid = {
    .dwLength = (WINUSB_COMPATIBLE_ID_HEADER_SIZE +                                  // 描述符总长度 = 头部固定尺寸 + (区段数 × 单个区段尺寸)
                 1*WINUSB_COMPATIBLE_ID_FUNCTION_SECTION_SIZE),                      // 此处只有 1 个功能区段，故乘以 1
    .bcdVersion = 0x0100,                                                            // OS 描述符版本号 1.00（BCD 编码，高字节主版本、低字节次版本）
    .wIndex = 0x0004,                                                                // 兼容 ID 功能描述符的索引值，Windows 按此 wIndex 请求该描述符
    .bNumSections = 1,                                                               // 功能区段的数量，本例只有 1 个接口区段
    .reserved = { 0, 0, 0, 0, 0, 0, 0 },                                             // 保留字段，必须全填 0
    .functions = {                                                                   // 功能区段数组，每个区段描述一个接口的兼容 ID
        {
            .bInterfaceNumber = 0,                                                   // 该区段适用的接口号，0 表示第一个（也是唯一的）接口
            .reserved0 = { 1 },                                                      // 保留字段，规范要求填 1
            .compatibleId = "WINUSB",                                                // 兼容 ID 字符串，固定为 "WINUSB" 以让 Windows 加载通用 WinUSB 驱动
            .subCompatibleId = "",                                                   // 子兼容 ID，本例留空（无特殊子驱动需求）
            .reserved1 = { 0, 0, 0, 0, 0, 0}                                         // 保留字段，必须全填 0
        },
    }
};

/* WinUSB 厂商请求(control transfer)的处理回调：当主机用厂商请求码查询 OS 描述符时被调用 */
static int winusb_control_vendor_request(usbd_device *usbd_dev,
                                         struct usb_setup_data *req,                // req：本次控制传输的 SETUP 包（含请求类型/请求码/wIndex 等字段）
                                         uint8_t **buf, uint16_t *len,              // buf/len：返回给主机的缓冲区指针与长度，由回调填充
                                         usbd_control_complete_callback* complete) { // complete：传输完成回调（本函数未使用）
    (void)complete;                  // 显式标记 complete 参数未使用，避免编译器产生未使用参数告警
    (void)usbd_dev;                  // 显式标记 usbd_dev 参数未使用，避免编译器告警

    if (req->bRequest != WINUSB_MS_VENDOR_CODE) {   // 若请求码不是 WinUSB 约定的 Microsoft 厂商码，本回调不处理
        return USBD_REQ_NEXT_CALLBACK;              // 返回"交给下一个回调"标记，让其它回调有机会处理该请求
    }

    int status = USBD_REQ_NOTSUPP;                  // 默认处理状态为"不支持"，随后按条件置为已处理或保持不支持
    if (((req->bmRequestType & USB_REQ_TYPE_RECIPIENT) == USB_REQ_TYPE_DEVICE) &&   // 判断请求目标是否为"整个设备"(DEVICE)
        (req->wIndex == WINUSB_REQ_GET_COMPATIBLE_ID_FEATURE_DESCRIPTOR)) {         // 且 wIndex 表示要获取"兼容 ID 特性描述符"
        *buf = (uint8_t*)(&winusb_wcid);            // 把返回缓冲区指向我们预先定义好的兼容 ID 描述符
        if (*len > winusb_wcid.dwLength) {          // 若主机请求的长度大于描述符实际长度，则截断
            *len = winusb_wcid.dwLength;            // 把实际返回长度限制为描述符真实长度，防止越界读
        }
        status = USBD_REQ_HANDLED;                  // 标记该请求已被成功处理
    } else if (((req->bmRequestType & USB_REQ_TYPE_RECIPIENT) == USB_REQ_TYPE_INTERFACE) &&  // 若请求目标是"接口"
               (req->wIndex == WINUSB_REQ_GET_EXTENDED_PROPERTIES_OS_FEATURE_DESCRIPTOR)) {  // 且请求"扩展属性 OS 特性描述符"
        status = USBD_REQ_NOTSUPP;                  // 本引导加载程序不实现扩展属性描述符，返回不支持
    } else {                                        // 其他任何情况（目标或 wIndex 不匹配）
        status = USBD_REQ_NOTSUPP;                  // 一律返回不支持
    }

    return status;                                  // 返回最终处理状态（已处理/不支持/交给下一回调）
}

/* 设置配置(set configuration)时的回调：在此注册厂商控制请求回调，使 Windows 能取兼容 ID */
static void winusb_set_config(usbd_device* usbd_dev, uint16_t wValue) {
    (void)wValue;                   // 显式标记 wValue（配置值）未使用，避免编译器告警
    usbd_register_control_callback( // 向 USB 设备栈注册一个控制传输回调
        usbd_dev,                   // 目标 USB 设备句柄
        USB_REQ_TYPE_VENDOR,        // 仅匹配"厂商(VENDOR)类型"的请求（bmRequestType 的 type 位段）
        USB_REQ_TYPE_TYPE,          // 掩码：只比较 type 位段（配合上一参数精确匹配厂商请求）
        winusb_control_vendor_request); // 注册的处理函数，即上面的兼容 ID 请求回调
}

/* WinUSB 模块初始化：注册一个特殊字符串描述符并登记配置回调，让 Windows 自动识别 WinUSB */
void winusb_setup(usbd_device* usbd_dev)
{
    usbd_register_extra_string(usbd_dev, 0xEE, "MSFT100!");  // 注册 Microsoft OS 字符串描述符：索引 0xEE、内容 "MSFT100!"，Windows 据此触发 OS 描述符查询
    usbd_register_set_config_callback(usbd_dev, winusb_set_config);  // 登记 set-config 回调，配置阶段会再次注册厂商请求回调

    /* Windows probes the compatible ID before setting the configuration,
       so also register the callback now */

    usbd_register_control_callback( // 由于 Windows 会在 set-config 之前就探测兼容 ID，这里提前注册厂商请求回调
        usbd_dev,                   // 目标 USB 设备句柄
        USB_REQ_TYPE_VENDOR,        // 仅匹配厂商类型请求
        USB_REQ_TYPE_TYPE,          // 掩码：只比较 type 位段
        winusb_control_vendor_request); // 注册的处理函数，与 set-config 回调中注册的是同一个
}
