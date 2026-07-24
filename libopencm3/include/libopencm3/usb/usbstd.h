/** @defgroup usb_type_defines USB Standard Structure Definitions

@brief <b>Defined Constants and Types for the USB Standard Structure
Definitions</b>

@ingroup USB_defines

@version 1.0.0

@author @htmlonly &copy; @endhtmlonly 2010
Gareth McMullin <gareth@blacksphere.co.nz>

@date 10 March 2013

A set of structure definitions for the USB control structures
defined in chapter 9 of the "Universal Serial Bus Specification Revision 2.0"
Available from the USB Implementers Forum - http://www.usb.org/

LGPL License Terms @ref lgpl_license
*/

/*
 * This file is part of the libopencm3 project.
 *
 * Copyright (C) 2010 Gareth McMullin <gareth@blacksphere.co.nz>
 *
 * This library is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library.  If not, see <http://www.gnu.org/licenses/>.
 */

/**@{*/

#ifndef __USBSTD_H               // 头文件保护宏：若未定义则进入，防止重复包含
#define __USBSTD_H               // 定义保护宏，与上一行成对，确保本头文件只被编译一次

#include <stdint.h>              // 包含标准整数类型头文件：提供 uint8_t / uint16_t 等定宽类型
#include <libopencm3/cm3/common.h> // 包含 libopencm3 公共定义头文件：提供通用类型与宏（部分 USB 代码依赖）

/*
 * This file contains structure definitions for the USB control structures
 * defined in chapter 9 of the "Universal Serial Bus Specification Revision 2.0"
 * Available from the USB Implementers Forum - http://www.usb.org/
 */

/* USB Setup Data structure - Table 9-2 */  		// USB 控制传输的 SETUP 包结构（规范表 9-2），8 字节
struct usb_setup_data {
	uint8_t bmRequestType;    		 				// 请求特征字节：bit7=数据传输方向，bit6..5=请求类型，bit4..0=接收者
	uint8_t bRequest;    		 					// 请求码（标准请求如 GET_DESCRIPTOR，或厂商自定义码）
	uint16_t wValue;    		 					// 请求参数值（含义随请求码而定，如描述符类型+索引）	
	uint16_t wIndex;           						// 请求索引值（常表示接口号/端点号或描述符索引）
	uint16_t wLength;          						// 数据阶段的长度（0 表示无数据阶段）
} __attribute__((packed));     						// packed 属性：取消结构体对齐填充，保证与线上 8 字节二进制布局完全一致

/* Class Definition */          					// 设备/接口类代码定义
#define USB_CLASS_VENDOR					0xFF   	// 厂商自定义类（Vendor-Specific Class），值 0xFF

/* bmRequestType bit definitions */            		// bmRequestType 各比特位段的定义
/* bit 7 : direction */                         	// 第 7 位：数据传输方向
#define USB_REQ_TYPE_DIRECTION				0x80   	// 方向位掩码（bmRequestType 的 bit7）
#define USB_REQ_TYPE_IN						0x80   	// 方向=主机入（设备到主机，即 IN）
/* bits 6..5 : type */                                   // 第 6..5 位：请求类型
#define USB_REQ_TYPE_TYPE					0x60   	// 类型位段掩码（bit6..5）
#define USB_REQ_TYPE_STANDARD				0x00   	// 标准请求（USB 规范定义）
#define USB_REQ_TYPE_CLASS					0x20   	// 类请求（由设备类规范定义）
#define USB_REQ_TYPE_VENDOR					0x40   	// 厂商请求（由厂商自定义）
/* bits 4..0 : recipient */                              // 第 4..0 位：接收者（请求目标）
#define USB_REQ_TYPE_RECIPIENT				0x1F   	// 接收者位段掩码（bit4..0）
#define USB_REQ_TYPE_DEVICE					0x00   	// 接收者=整个设备
#define USB_REQ_TYPE_INTERFACE				0x01   	// 接收者=指定接口
#define USB_REQ_TYPE_ENDPOINT				0x02   	// 接收者=指定端点
#define USB_REQ_TYPE_OTHER					0x03   	// 接收者=其它

/* USB Standard Request Codes - Table 9-4 */    	// USB 标准请求码（规范表 9-4）
#define USB_REQ_GET_STATUS					0       // 获取状态
#define USB_REQ_CLEAR_FEATURE				1       // 清除特性
/* Reserved for future use: 2 */                	// 保留（值为 2，留作将来使用）
#define USB_REQ_SET_FEATURE					3       // 设置特性
/* Reserved for future use: 3 */                	// 保留（值为 4，留作将来使用）
#define USB_REQ_SET_ADDRESS					5       // 设置设备地址
#define USB_REQ_GET_DESCRIPTOR				6       // 获取描述符
#define USB_REQ_SET_DESCRIPTOR				7       // 设置描述符
#define USB_REQ_GET_CONFIGURATION			8       // 获取当前配置
#define USB_REQ_SET_CONFIGURATION			9       // 设置配置
#define USB_REQ_GET_INTERFACE				10      // 获取接口当前备选设置
#define USB_REQ_SET_INTERFACE				11      // 设置接口备选设置
#define USB_REQ_SET_SYNCH_FRAME				12      // 设置同步帧

/* USB Descriptor Types - Table 9-5 */          	// USB 描述符类型（规范表 9-5）
#define USB_DT_DEVICE						1       // 设备描述符
#define USB_DT_CONFIGURATION				2       // 配置描述符
#define USB_DT_STRING						3       // 字符串描述符
#define USB_DT_INTERFACE					4       // 接口描述符
#define USB_DT_ENDPOINT						5       // 端点描述符
#define USB_DT_DEVICE_QUALIFIER				6       // 设备限定符描述符（用于全/高速切换）
#define USB_DT_OTHER_SPEED_CONFIGURATION	7       // 其它速度配置描述符
#define USB_DT_INTERFACE_POWER				8       // 接口电源描述符
/* From ECNs */                                     // 来自工程变更通知(ECN)的扩展类型
#define USB_DT_OTG							9       // OTG 描述符
#define USB_DT_DEBUG						10      // 调试描述符
#define USB_DT_INTERFACE_ASSOCIATION		11      // 接口关联描述符(IAD)
/* USB 3.1 Descriptor Types - Table 9-6 */          // USB 3.1 描述符类型（规范表 9-6）
#define USB_DT_BOS							15      // BOS（二进制设备对象存储）描述符
#define USB_DT_DEVICE_CAPABILITY			16      // 设备能力描述符
#define USB_DT_SUPERSPEED_USB_ENDPOINT_COMPANION 48       // 超高速端点伴随描述符
#define USB_DT_SUPERSPEEDPLUS_ISOCHRONOUS_ENDPOINT_COMPANION 49  // 超高速+(SSP)等时端点伴随描述符

/* USB Standard Feature Selectors - Table 9-6 */    // USB 标准特性选择器（规范表 9-6）
#define USB_FEAT_ENDPOINT_HALT				0       // 端点暂停（STALL）特性
#define USB_FEAT_DEVICE_REMOTE_WAKEUP		1       // 设备远程唤醒特性
#define USB_FEAT_TEST_MODE					2       // 测试模式特性

/* Information Returned by a GetStatus() Request to a Device - Figure 9-4 */  // GetStatus 对设备返回的状态位（图 9-4）
#define USB_DEV_STATUS_SELF_POWERED			0x01    // 设备自供电
#define USB_DEV_STATUS_REMOTE_WAKEUP		0x02    // 设备支持远程唤醒

/* USB Standard Device Descriptor - Table 9-8 */    // USB 标准设备描述符（规范表 9-8）
struct usb_device_descriptor {
	uint8_t bLength;            					// 描述符长度（字节），本结构为 18
	uint8_t bDescriptorType;    					// 描述符类型，应为 USB_DT_DEVICE(1)
	uint16_t bcdUSB;    							// USB 规范版本号（BCD，如 0x0200 表示 2.0）	
	uint8_t bDeviceClass;    						// 设备类代码（0 表示由接口定义类）
	uint8_t bDeviceSubClass;    					// 设备子类代码
	uint8_t bDeviceProtocol;    					// 设备协议代码
	uint8_t bMaxPacketSize0;    					// 端点 0 的最大包大小（8/16/32/64）	
	uint16_t idVendor;          					// 厂商 ID（VID）
	uint16_t idProduct;          					// 产品 ID（PID）
	uint16_t bcdDevice;         					// 设备版本号（BCD）
	uint8_t iManufacturer;      					// 厂商字符串描述符索引（0 表示无）
	uint8_t iProduct;          						// 产品字符串描述符索引
	uint8_t iSerialNumber;     						// 序列号字符串描述符索引	
	uint8_t bNumConfigurations;    					// 设备支持的配置数量
} __attribute__((packed));     						// packed：取消对齐填充，保证与线上 18 字节布局一致

#define USB_DT_DEVICE_SIZE sizeof(struct usb_device_descriptor)  // 设备描述符大小（编译期计算，=18）

/* USB Device_Qualifier Descriptor - Table 9-9
 * Not used in this implementation.
 */                                                 // 设备限定符描述符（表 9-9）；本实现未使用
struct usb_device_qualifier_descriptor {
	uint8_t bLength;            					// 描述符长度（字节），本结构为 10
	uint8_t bDescriptorType;    					// 描述符类型，应为 USB_DT_DEVICE_QUALIFIER(6)
	uint16_t bcdUSB;    							// USB 规范版本号（BCD）
	uint8_t bDeviceClass;    						// 设备类代码
	uint8_t bDeviceSubClass;    					// 设备子类代码
	uint8_t bDeviceProtocol;    					// 设备协议代码
	uint8_t bMaxPacketSize0;    					// 端点 0 最大包大小（另一速度下）
	uint8_t bNumConfigurations; 					// 另一速度下支持的配置数量
	uint8_t bReserved;          					// 保留字节，应设为 0
} __attribute__((packed));     						// packed：取消对齐填充

/* USB Standard Configuration Descriptor - Table 9-10 */  // USB 标准配置描述符（规范表 9-10）
struct usb_config_descriptor {
	uint8_t bLength;            					// 描述符长度（字节），本结构标准部分为 9
	uint8_t bDescriptorType;    					// 描述符类型，应为 USB_DT_CONFIGURATION(2)
	uint16_t wTotalLength;    						// 此配置（含所有接口/端点描述符）的总长度	
	uint8_t bNumInterfaces;    						// 该配置包含的接口数量	
	uint8_t bConfigurationValue;    				// 配置值（SetConfiguration 时引用）
	uint8_t iConfiguration;     					// 配置字符串描述符索引
	uint8_t bmAttributes;    						// 配置属性位：bit7 恒为 1，bit6 自供电，bit5 远程唤醒
	uint8_t bMaxPower;          					// 最大功耗（单位 2mA，如 50 表示 100mA）

	/* Descriptor ends here.  The following are used internally: */  // 描述符到此结束，以下字段仅供栈内部使用
	const struct usb_interface 
	{
		uint8_t *cur_altsetting;    							// 指向当前激活的接口备选设置指针
		uint8_t num_altsetting;    								// 该接口拥有的备选设置数量
		const struct usb_iface_assoc_descriptor *iface_assoc;  	// 关联的接口关联描述符（IAD）指针
		const struct usb_interface_descriptor *altsetting;     	// 指向备选设置描述符数组的指针
	} *interface;                        						// interface：指向接口数组（每项一个接口）的指针
} __attribute__((packed));     									// packed：取消对齐填充
#define USB_DT_CONFIGURATION_SIZE			9       			// 配置描述符标准部分大小（不含内部字段，=9）

/* USB Configuration Descriptor bmAttributes bit definitions */  // 配置描述符 bmAttributes 位定义
#define USB_CONFIG_ATTR_DEFAULT				0x80				/** always required (USB2.0 table 9-10) */  // bit7 恒为 1（必设，规范表 9-10）
#define USB_CONFIG_ATTR_SELF_POWERED		0x40                // bit6：自供电
#define USB_CONFIG_ATTR_REMOTE_WAKEUP		0x20                // bit5：支持远程唤醒

/* Other Speed Configuration is the same as Configuration Descriptor.
 *  - Table 9-11
 */                                                  			// 其它速度配置描述符结构与配置描述符相同（表 9-11）

/* USB Standard Interface Descriptor - Table 9-12 */  			// USB 标准接口描述符（规范表 9-12）
struct usb_interface_descriptor
{
	uint8_t bLength;            								// 描述符长度（字节），本结构标准部分为 9
	uint8_t bDescriptorType;    								// 描述符类型，应为 USB_DT_INTERFACE(4)
	uint8_t bInterfaceNumber;  									// 接口编号（0 起）
	uint8_t bAlternateSetting;  								// 备选设置编号
	uint8_t bNumEndpoints;     									// 该接口使用的端点数量（不含端点 0）
	uint8_t bInterfaceClass;   									// 接口类代码
	uint8_t bInterfaceSubClass;									// 接口子类代码
	uint8_t bInterfaceProtocol;									// 接口协议代码
	uint8_t iInterface;        									// 接口字符串描述符索引

	/* Descriptor ends here.  The following are used internally: */  // 描述符到此结束，以下字段仅供栈内部使用
	const struct usb_endpoint_descriptor *endpoint;  			// 指向该接口端点描述符数组的指针
	const void *extra;											// 指向附加描述符（如 HID 报告描述符）的指针
	int extralen;              									// 附加描述符的字节长度
} __attribute__((packed));     									// packed：取消对齐填充

#define USB_DT_INTERFACE_SIZE			9       				// 接口描述符标准部分大小（=9）

/* USB Standard Endpoint Descriptor - Table 9-13 */  			// USB 标准端点描述符（规范表 9-13）
struct usb_endpoint_descriptor 
{
	uint8_t bLength;            								// 描述符长度（字节），本结构标准部分为 7
	uint8_t bDescriptorType;   									// 描述符类型，应为 USB_DT_ENDPOINT(5)
	uint8_t bEndpointAddress;  									// 端点地址：bit7=方向(1=IN)，bit3..0=端点号
	uint8_t bmAttributes;      									// 端点属性：bit1..0=传输类型，等时端点另有同步/用途位
	uint16_t wMaxPacketSize;    								// 该端点支持的最大数据包大小
	uint8_t bInterval;         									// 轮询间隔（中断/等时端点用，单位随速度而定）

	/* Descriptor ends here.  The following are used internally: */  // 描述符到此结束，以下字段仅供栈内部使用
	const void *extra;											// 指向附加描述符的指针
	int extralen;              									// 附加描述符的字节长度
} __attribute__((packed));     									// packed：取消对齐填充
#define USB_DT_ENDPOINT_SIZE		7       					// 端点描述符标准部分大小（=7）

struct usb_device_capability_descriptor 						// 设备能力描述符（BOS 的子描述符）
{    					
    uint8_t bLength;            								// 描述符长度（字节）
    uint8_t bDescriptorType;   									// 描述符类型，应为 USB_DT_DEVICE_CAPABILITY(16)
    uint8_t bDevCapabilityType;									// 设备能力类型（见下方 USB_DC_* 宏）
} __attribute__((packed));     									// packed：取消对齐填充

struct usb_bos_descriptor 										// BOS（Binary Object Store）描述符
{        
    uint8_t bLength;            								// 描述符长度（字节）
    uint8_t bDescriptorType;   									// 描述符类型，应为 USB_DT_BOS(15)
    uint16_t wTotalLength;     									// BOS 及其所有子能力描述符的总长度
    uint8_t bNumDeviceCaps;    									// 包含的设备能力描述符数量
    /* Descriptor ends here.  The following are used internally: */  // 描述符到此结束，以下字段仅供栈内部使用
    const struct usb_device_capability_descriptor **capabilities;  // 指向设备能力描述符指针数组的指针
} __attribute__((packed));     // packed：取消对齐填充

#define USB_DT_BOS_SIZE 5            							// BOS 描述符标准部分大小（=5）

/* USB Device Capability Types - USB 3.1 Table 9-14 */  		// 设备能力类型（USB 3.1 表 9-14）
#define USB_DC_WIRELESS_USB 				1       			// 无线 USB 能力
#define USB_DC_USB_2_0_EXTENSION 			2       			// USB 2.0 扩展能力
#define USB_DC_SUPERSPEED_USB 				3     				// 超高速 USB 能力
#define USB_DC_CONTAINER_ID 				4       			// 容器 ID 能力
#define USB_DC_PLATFORM 					5           		// 平台能力（如微软 OS 描述符所用）
#define USB_DC_POWER_DELIVERY_CAPABILITY 	6  					// 电力传输(PD)能力
#define USB_DC_BATTERY_INFO_CAPABILITY 		7    				// 电池信息能力
#define USB_DC_PD_CONSUMER_PORT_CAPABILITY 	8 					// PD 消费端口能力
#define USB_DC_PD_PROVIDER_PORT_CAPABILITY 	9 					// PD 供应端口能力
#define USB_DC_SUPERSPEED_PLUS 				10     				// 超高速+（SSP）能力
#define USB_DC_PRECISION_TIME_MEASUREMENT 	11 					// 精密时间测量能力
#define USB_DC_WIRELESS_USB_EXT 			12					// 无线 USB 扩展能力

/* USB bEndpointAddress helper macros */               			// 端点地址(bEndpointAddress)构造辅助宏
#define USB_ENDPOINT_ADDR_OUT(x) (x)    			 			// 由端点号 x 构造 OUT（主机到设备）端点地址
#define USB_ENDPOINT_ADDR_IN(x) (0x80 | (x))  					// 由端点号 x 构造 IN（设备到主机）端点地址（置 bit7）

/* USB Endpoint Descriptor bmAttributes bit definitions - Table 9-13 */  // 端点描述符 bmAttributes 位定义（表 9-13）
/* bits 1..0 : transfer type */                        			// bit1..0：传输类型
#define USB_ENDPOINT_ATTR_CONTROL			0x00    			// 控制传输
#define USB_ENDPOINT_ATTR_ISOCHRONOUS		0x01    			// 等时传输
#define USB_ENDPOINT_ATTR_BULK				0x02    			// 批量传输	
#define USB_ENDPOINT_ATTR_INTERRUPT			0x03    			// 中断传输
#define USB_ENDPOINT_ATTR_TYPE				0x03    			// 传输类型位段掩码（bit1..0）

/* bits 3..2 : Sync type (only if ISOCHRONOUS) */      // bit3..2：同步类型（仅等时端点有效）
#define USB_ENDPOINT_ATTR_NOSYNC			0x00    			// 无同步
#define USB_ENDPOINT_ATTR_ASYNC				0x04    			// 异步同步
#define USB_ENDPOINT_ATTR_ADAPTIVE			0x08    			// 自适应同步
#define USB_ENDPOINT_ATTR_SYNC				0x0C    			// 同步
#define USB_ENDPOINT_ATTR_SYNCTYPE			0x0C    			// 同步类型位段掩码（bit3..2）

/* bits 5..4 : usage type (only if ISOCHRONOUS) */     // bit5..4：用途类型（仅等时端点有效）
#define USB_ENDPOINT_ATTR_DATA				0x00    			// 数据用途
#define USB_ENDPOINT_ATTR_FEEDBACK			0x10    			// 反馈用途
#define USB_ENDPOINT_ATTR_IMPLICIT_FEEDBACK_DATA 0x20 			// 隐式反馈数据用途
#define USB_ENDPOINT_ATTR_USAGETYPE			0x30    			// 用途类型位段掩码（bit5..4）

/* Table 9-15 specifies String Descriptor Zero.
 * Table 9-16 specified UNICODE String Descriptor.
 */                                                  // 表 9-15 规定字符串描述符零（支持的语言列表）；表 9-16 规定 UNICODE 字符串描述符
struct usb_string_descriptor {
	uint8_t bLength;            // 描述符长度（字节）= 2 + 字符串 UTF-16LE 字节数
	uint8_t bDescriptorType;    // 描述符类型，应为 USB_DT_STRING(3)
	uint16_t wData[];           // 柔性数组：存放 UTF-16LE 编码的字符串数据（或语言 ID 列表）
} __attribute__((packed));     // packed：取消对齐填充

/* From ECN: Interface Association Descriptors, Table 9-Z */  // 来自 ECN：接口关联描述符 IAD（表 9-Z）
struct usb_iface_assoc_descriptor {
	uint8_t bLength;            // 描述符长度（字节），本结构为 8
	uint8_t bDescriptorType;    // 描述符类型，应为 USB_DT_INTERFACE_ASSOCIATION(11)
	uint8_t bFirstInterface;    // 关联中第一个接口的编号
	uint8_t bInterfaceCount;    // 关联的连续接口数量
	uint8_t bFunctionClass;     // 功能类代码
	uint8_t bFunctionSubClass;  // 功能子类代码
	uint8_t bFunctionProtocol;  // 功能协议代码
	uint8_t iFunction;          // 功能字符串描述符索引
} __attribute__((packed));     // packed：取消对齐填充
#define USB_DT_INTERFACE_ASSOCIATION_SIZE \
				sizeof(struct usb_iface_assoc_descriptor)  // IAD 描述符大小（编译期计算，=8）

enum usb_language_id {        // 语言 ID 枚举（字符串描述符支持的语言）
	USB_LANGID_ENGLISH_US = 0x409,  // 美式英语语言 ID（0x0409）
};
#endif                           // 与 #ifndef __USBSTD_H 配对的结束（头文件保护结束）

/**@}*/
