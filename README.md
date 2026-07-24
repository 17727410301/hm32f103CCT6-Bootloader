<!--
 * @Author: 17688755391 64307907+17688755391@users.noreply.github.com
 * @Date: 2026-07-15 19:56:09
 * @LastEditors: 17688755391 64307907+17688755391@users.noreply.github.com
 * @LastEditTime: 2026-07-24 11:54:31
 * @FilePath: \MH32F103ABootloader\README.md
 * @Description: 这是默认设置,请设置`customMade`, 打开koroFileHeader查看配置 进行设置: https://github.com/OBKoro1/koro1FileHeader/wiki/%E9%85%8D%E7%BD%AE
-->
# 面向 MH32F103A 的 UF2 引导加载程序（Bootloader）

本项目最初基于 https://github.com/devanlai/dapboot 进行 fork，但已移除其 DFU 功能，
改用支持 [UF2](https://github.com/Microsoft/uf2) 的 USB 大容量存储设备（U 盘）方式。

搭载本引导加载程序的开发板，可在 https://maker.makecode.com 上，
通过网页界面使用图形化编程语言或 TypeScript（带类型的 JavaScript）进行烧录。

## 通过二进制文件烧录引导加载程序

你需要一个 STLink/v2（或其他调试器）来进行烧录。

* 访问 https://github.com/mmoskal/uf2-stm32f103/releases
* 下载最新的 ZIP 文件（`uf2-stm32f103-vX.Y.Z.zip`）
* 运行命令：`openocd -f interface/stlink-v2.cfg -f target/stm32f1x.cfg -c "program uf2boot-BLUEPILL.bin verify reset exit 0x8000000"`
* 查看是否出现 `BLUEPILL` 磁盘；如果未出现，请复位开发板；此时 LED 应以约每秒一次的频率渐明渐暗地闪烁

## 编译说明

默认编译目标是一块通用的 HM32F103A 开发板，其 LED 连接在 PC13 引脚上，
通常被称为“蓝 pill（BluePill）”开发板。

如需编译其他目标，可在调用 `make` 时覆盖 `TARGET` 变量：

    make clean
    make TARGET=STLINK

### 编译目标

| 目标名称    | 说明                                          | 链接                                               |
| ----------- | --------------------------------------------- | -------------------------------------------------- |
| `BLUEPILL`  | 廉价的开发板                                  | http://wiki.stm32duino.com/index.php?title=Blue_Pill |
| `MAPLEMINI` | LeafLabs Maple Mini 开发板及其克隆衍生型号     | http://wiki.stm32duino.com/index.php?title=Maple_Mini |
| `STLINK`    | STLink/v2 硬件克隆版                          | https://wiki.paparazziuav.org/wiki/STLink#Clones   |
| `PXT32`     | MakeCode Arcade 游戏机（目前在 Arcade 站点上已禁用） | https://arcade.makecode.com                     |

## 烧录说明

`make flash` 目标会使用 openocd 将引导加载程序上传到已连接的开发板。

默认情况下，Makefile 假定你使用的是基于 STLink v2 的调试探针，但可以通过覆盖 `OOCD_INTERFACE` 变量来更改。例如：

    make OOCD_INTERFACE=interface/cmsis-dap.cfg flash

## 覆盖默认配置

可以通过创建一个 `local.mk` 文件来设置本地的 Makefile 配置，该文件会被自动包含。

下面是一个 `local.mk` 示例，它将默认编译目标改为 STLink/v2，并使用未修改的 STLink/v2 进行烧录：

    TARGET ?= STLINK
    OOCD_INTERFACE ?= interface/stlink-v2.cfg

## 使用引导加载程序

### 为引导加载程序编译应用程序

引导加载程序占用 Flash 起始的 16KiB 空间，因此你的应用程序必须将其 Flash 内容偏移 16KiB。
这可以通过相应地修改你的链接脚本或相关编译标志来实现。

### 切换到引导加载程序

引导加载程序可被配置为查找任意特征模式，但 MH32F103A 目标的默认行为是
在 RTC 备份寄存器中存放一个“魔法值（magic value）”。写入该魔法值后复位开发板，
系统将运行引导加载程序，而非主应用程序。

### WebUSB

目前暂不支持 WebUSB。

## 许可协议

dapboot 项目的全部内容采用与 GNU 宽通用公共许可证第 3 版（LGPL v3）相兼容的条款进行许可。

dapboot 项目中和 libopencm3 无关的部分，采用限制更宽松的 ISC 许可证，
除非在特定文件头部另有说明。

UF2 相关部分采用 MIT 许可证。

完整详情请参阅 LICENSE 文件。
