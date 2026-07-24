# MH32F103ACCT6 Bootloader 迁移实施计划

> **供自动化执行者使用：** 必须使用 `superpowers:executing-plans`，逐任务执行并在检查点复核。步骤使用复选框跟踪。

**目标：** 将当前 STM32F103 Bootloader 构建目标替换为 MH32F103ACCT6，接入 `src/MH32F10xLib`，生成位于 `0x08000000`、不超过 16 KiB 的可烧录镜像。

**架构：** MCU 相关的时钟、GPIO、备份寄存器和 Flash 操作迁移到 MH32 厂商外设库；UF2、DFU、MSC、WebUSB、libopencm3 USB Device 驱动和启动向量保持不变。新增静态迁移检查脚本和 ELF 布局检查，确保 256 KiB Flash、64 KiB SRAM、`0x08004000` 应用边界不会回退。

**技术栈：** C11、CMake 3.22+、Ninja、Arm GNU Toolchain、MH32F10x 标准外设库、libopencm3 USB Device、Python 3。

## 全局约束

- 目标芯片固定为 MH32F103ACCT6。
- Bootloader Flash 固定为 `0x08000000` 至 `0x08003FFF`，最大 16 KiB。
- 用户应用固定从 `0x08004000` 开始，Flash 上界固定为 `0x08040000`。
- SRAM 固定为 `0x20000000` 至 `0x2000FFFF`，共 64 KiB。
- 保持现有 USB 描述符、UF2 Family ID、产品名和输出文件名不变。
- 不修改 `src/MH32F10xLib` 中的厂商源码；缺失的 CMSIS 定义放入新的目标目录。
- 当前目录不是 Git 仓库，所有“提交”步骤改为记录变更清单，不执行 `git commit`。

## 文件结构

- 新建 `Scripts/verify_mh32_migration.py`：检查源码配置、链接布局和可选 ELF 段地址。
- 新建 `src/mh32f103/config.h`：MH32F103ACCT6 的容量和应用分区常量。
- 新建 `src/mh32f103/mh32f103_bootloader.ld`：16 KiB Bootloader、64 KiB SRAM 链接布局。
- 新建 `src/mh32f103/cmsis/core_cm3.h`：厂商头文件所需的最小 Cortex-M3 CMSIS 兼容定义。
- 新建 `src/mh32f103/mh32f10x_conf.h`：补齐厂商包缺失的外设库配置和参数断言宏。
- 新建 `src/mh32f103/backup.h`、`src/mh32f103/backup.c`：使用 MH32 BKP/PWR 接口保存 32 位启动命令。
- 新建 `src/mh32f103/target_mh32f103.c`：实现 `target.h` 的 MH32 MCU 接口。
- 修改 `CMakeLists.txt`：选择 MH32 目标、编译厂商库并链接现有 USB 栈。
- 修改 `CMakePresets.json`：Release/Debug 默认选择 `MH32F103ACCT6`。

---

### 任务 1：建立迁移契约检查和存储器布局

**文件：**

- 新建：`Scripts/verify_mh32_migration.py`
- 新建：`src/mh32f103/config.h`
- 新建：`src/mh32f103/mh32f103_bootloader.ld`

**接口：**

- 输入：工程根目录；可选 ELF 路径。
- 输出：所有契约满足时退出码 0；任何芯片、地址、容量或 ELF 段越界时退出码 1。

- [ ] **步骤 1：先写失败的静态契约检查**

脚本必须检查以下精确条件：

```python
required_text = {
    "src/mh32f103/config.h": [
        "#define APP_BASE_ADDRESS 0x08004000UL",
        "#define FLASH_END_ADDRESS 0x08040000UL",
        "#define FLASH_PAGE_SIZE 1024UL",
    ],
    "src/mh32f103/mh32f103_bootloader.ld": [
        "ORIGIN = 0x08000000, LENGTH = 16K",
        "ORIGIN = 0x20000000, LENGTH = 64K",
    ],
    "CMakePresets.json": ['"TARGET": "MH32F103ACCT6"'],
}
```

脚本用 `pathlib.Path` 读取文件；文件缺失或文本缺失时打印 `错误: ...` 并返回 1。

- [ ] **步骤 2：运行检查，确认因 MH32 文件尚不存在而失败**

运行：

```powershell
python Scripts/verify_mh32_migration.py
```

预期：退出码 1，至少报告 `src/mh32f103/config.h` 不存在。

- [ ] **步骤 3：添加 MH32 板级配置**

`config.h` 保持现有 MSLM USB/UF2 身份，仅把容量定义改为：

```c
#define APP_BASE_ADDRESS 0x08004000UL
#define FLASH_END_ADDRESS 0x08040000UL
#define FLASH_PAGE_SIZE 1024UL
#define DFU_UPLOAD_AVAILABLE 1
#define DFU_DOWNLOAD_AVAILABLE 1
#define UF2_FAMILY 0x5ee21072
```

其余 `HAVE_LED`、`HAVE_BUTTON`、`HAVE_USB_PULLUP_CONTROL`、`VOLUME_LABEL`、
`PRODUCT_NAME` 和 `BOARD_ID` 与 `src/stm32f103/MSLM/config.h` 一致。

- [ ] **步骤 4：添加链接脚本**

链接脚本的有效内容为：

```ld
MEMORY
{
    rom (rx)  : ORIGIN = 0x08000000, LENGTH = 16K
    ram (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
INCLUDE libopencm3_stm32f1.ld
```

- [ ] **步骤 5：再次运行检查**

运行：`python Scripts/verify_mh32_migration.py`

预期：仍失败，但只报告尚未完成的 CMake 目标配置，不再报告配置头或链接脚本。

- [ ] **步骤 6：记录变更清单**

记录：`Scripts/verify_mh32_migration.py`、`src/mh32f103/config.h`、
`src/mh32f103/mh32f103_bootloader.ld`。当前目录无 Git，不提交。

### 任务 2：接入厂商库和最小 CMSIS 兼容层

**文件：**

- 新建：`src/mh32f103/cmsis/core_cm3.h`
- 新建：`src/mh32f103/mh32f10x_conf.h`
- 修改：`CMakeLists.txt`
- 修改：`CMakePresets.json`

**接口：**

- 产出静态库目标 `mh32f10x_vendor`。
- 对 Bootloader 暴露 `src/MH32F10xLib/inc` 和 `src/mh32f103/cmsis`。

- [ ] **步骤 1：让契约检查覆盖厂商库源文件集合**

在脚本中要求 `CMakeLists.txt` 同时包含：

```text
mh32f10x_rcc.c
mh32f10x_gpio.c
mh32f10x_flash.c
mh32f10x_pwr.c
mh32f10x_bkp.c
USE_STDPERIPH_DRIVER
mh32f10x_conf.h
```

- [ ] **步骤 2：运行检查并确认失败原因是 CMake 尚未接入厂商库**

运行：`python Scripts/verify_mh32_migration.py`

预期：退出码 1，报告 `CMakeLists.txt` 缺少上述厂商库标记。

- [ ] **步骤 3：添加最小 CMSIS 兼容头**

兼容头必须提供厂商 `mh32f10x.h` 和 PWR 源码实际使用的定义：

```c
#define __I  volatile const
#define __O  volatile
#define __IO volatile
#define __WFI() __asm volatile ("wfi")
#define __WFE() __asm volatile ("wfe")

typedef struct {
    __I  uint32_t CPUID;
    __IO uint32_t ICSR;
    __IO uint32_t VTOR;
    __IO uint32_t AIRCR;
    __IO uint32_t SCR;
    __IO uint32_t CCR;
    __IO uint8_t SHP[12];
    __IO uint32_t SHCSR;
    __IO uint32_t CFSR;
    __IO uint32_t HFSR;
    __IO uint32_t DFSR;
    __IO uint32_t MMFAR;
    __IO uint32_t BFAR;
    __IO uint32_t AFSR;
} SCB_Type;

#define SCB_BASE 0xE000ED00UL
#define SCB ((SCB_Type *)SCB_BASE)
```

兼容头还要提供 `__DSB()` 和 `NVIC_SystemReset()`；后者写入带 VECTKEY 的 AIRCR
`SYSRESETREQ` 位并等待复位。这样目标文件不必同时包含厂商 CMSIS 与 libopencm3
SCB 头，避免重复的 SCB 宏定义。

- [ ] **步骤 4：补齐厂商外设库配置头**

`mh32f10x_conf.h` 包含 RCC、GPIO、FLASH、PWR、BKP 五个外设头，并在未开启
完整断言时定义：

```c
#define assert_param(expr) ((void)0)
```

- [ ] **步骤 5：修改 CMake 目标和源文件**

当 `TARGET` 为 `MH32F103ACCT6` 时设置：

```cmake
set(TARGET_COMMON_DIR "${CMAKE_SOURCE_DIR}/src/mh32f103")
set(TARGET_SPEC_DIR "${CMAKE_SOURCE_DIR}/src/mh32f103")
set(LDSCRIPT "${CMAKE_SOURCE_DIR}/src/mh32f103/mh32f103_bootloader.ld")
```

新建 `mh32f10x_vendor` 静态库，只加入五个厂商 `.c` 文件；添加两个 include 路径，
定义 `USE_STDPERIPH_DRIVER` 和 `HSE_VALUE=8000000UL`，并链接到主目标。保留
`STM32F1` 宏供 libopencm3 USB 驱动选择兼容的 F1 USB FS 实现。

- [ ] **步骤 6：更新预设并运行静态检查**

把 Debug/Release 的 `TARGET` 都改为 `MH32F103ACCT6`，运行：

```powershell
python Scripts/verify_mh32_migration.py
```

预期：静态配置检查通过；如果还未实现目标层，完整编译仍会失败。

- [ ] **步骤 7：记录变更清单**

记录：`src/mh32f103/cmsis/core_cm3.h`、`src/mh32f103/mh32f10x_conf.h`、
`CMakeLists.txt`、`CMakePresets.json`。

### 任务 3：实现 MH32 备份寄存器和 MCU 目标层

**文件：**

- 新建：`src/mh32f103/backup.h`
- 新建：`src/mh32f103/backup.c`
- 新建：`src/mh32f103/target_mh32f103.c`

**接口：**

- 实现：`backup_write(enum BackupRegister reg, uint32_t value)`。
- 实现：`backup_read(enum BackupRegister reg) -> uint32_t`。
- 实现：`target.h` 中全部 MCU 目标函数，签名保持不变。

- [ ] **步骤 1：扩展静态检查，要求目标层使用 MH32 API 和正确边界**

脚本要求目标层包含：

```text
RCC_PLLConfig(RCC_PLLSource_HSE_Div1, RCC_PLLMul_9)
RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_1Div5)
FLASH_ErasePage
FLASH_ProgramHalfWord
FLASH_END_ADDRESS
SCB->VTOR = APP_BASE_ADDRESS
```

同时要求 `backup.c` 包含 `BKP_WriteBackupRegister`、`BKP_ReadBackupRegister` 和
`PWR_BackupAccessCmd(ENABLE)`。

- [ ] **步骤 2：运行检查并确认因目标层文件缺失而失败**

运行：`python Scripts/verify_mh32_migration.py`

预期：退出码 1，报告 `target_mh32f103.c` 和 `backup.c` 不存在。

- [ ] **步骤 3：实现备份寄存器**

每个 32 位逻辑寄存器使用两个连续 16 位 BKP 寄存器。`BKP0` 映射到
`BKP_DR1/BKP_DR2`，`BKP1` 映射到 `BKP_DR3/BKP_DR4`，依次类推。每次访问前执行：

```c
RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
PWR_BackupAccessCmd(ENABLE);
```

- [ ] **步骤 4：实现时钟、GPIO和 USB 初始化**

时钟顺序固定为 RCC 复位、HSE 启动、Flash 两等待周期、AHB 1 分频、APB1 2 分频、
APB2 1 分频、HSE×9 PLL、PLL 成为系统时钟、PLL/1.5 作为 48 MHz USB 时钟。
如果 HSE 或 PLL 在有界轮询内未就绪，保持在安全死循环，不以错误 USB 时钟继续。

GPIO 初始化开启 GPIOA/B/C 时钟；无外部 USB 上拉控制时把 PA12 配置为 10 MHz
推挽输出并拉低，延时后恢复为浮空输入，让 USB D+ 重新连接。USB 外设通过
`RCC_APB1PeriphResetCmd()` 复位，并返回 `&st_usbfs_v1_usb_driver`。

- [ ] **步骤 5：实现启动选择、UID 和应用跳转准备**

保持现有 `CMD_BOOT`、`CMD_APP`、按钮和双击逻辑。系统复位调用
`NVIC_SystemReset()`。向量表使用：

```c
SCB->VTOR = APP_BASE_ADDRESS;
```

序列号暂沿用 STM32F1 兼容 UID 地址 `0x1FFFF7E8` 的 96 位内容，以大写十六进制
写入目标缓冲区并严格遵守 `max_chars`。该地址必须在硬件验证时确认。

- [ ] **步骤 6：实现 Flash 操作和边界保护**

擦除页地址按 1 KiB 向下对齐。只有 `dest >= APP_BASE_ADDRESS` 且整个半字数组
终点不超过 `FLASH_END_ADDRESS` 时允许操作。`FLASH_ErasePage()` 或
`FLASH_ProgramHalfWord()` 返回值不是 `FLASH_COMPLETE` 时立即返回 `false`；每个
半字编程后回读校验。`target_get_max_firmware_size()` 固定返回：

```c
return FLASH_END_ADDRESS - APP_BASE_ADDRESS;
```

- [ ] **步骤 7：运行静态检查和首次完整编译**

运行：

```powershell
python Scripts/verify_mh32_migration.py
cmake --preset Release --fresh
cmake --build --preset Release
```

预期：静态检查通过；编译退出码 0。若出现头文件冲突，只调整 MH32 目标层的
include 边界，不修改 USB 上层协议文件。

- [ ] **步骤 8：记录变更清单**

记录：`src/mh32f103/backup.h`、`src/mh32f103/backup.c`、
`src/mh32f103/target_mh32f103.c`。

### 任务 4：验证 ELF、镜像边界和发布产物

**文件：**

- 修改：`Scripts/verify_mh32_migration.py`
- 可能修改：`CMakeLists.txt`（仅限暴露 `objdump` 路径或增加验证目标）

**接口：**

- `python Scripts/verify_mh32_migration.py build/Release/uf2-dfu.elf` 同时执行静态和
  ELF 布局检查。

- [ ] **步骤 1：先添加会识别错误 ELF 的布局检查**

脚本调用 `arm-none-eabi-objdump -h <elf>`，解析带 `ALLOC` 的段，检查：

```text
Flash 段：VMA/LMA 必须位于 0x08000000..0x08003FFF
RAM 段：VMA 必须位于 0x20000000..0x2000FFFF
```

同时检查 `.bin` 文件大小不超过 16384 字节，并用 `arm-none-eabi-size` 输出作为
报告证据。

- [ ] **步骤 2：用旧构建产物确认检查能够捕获旧 SRAM 布局或配置**

运行：

```powershell
python Scripts/verify_mh32_migration.py build/Release/uf2-dfu.elf
```

预期：在 MH32 全新构建前，检查至少因源配置或产物时间/布局不匹配失败；不得把
旧 STM32 构建误报为完成。

- [ ] **步骤 3：全新配置和编译**

运行：

```powershell
cmake --preset Release --fresh
cmake --build --preset Release --verbose
```

预期：退出码 0，生成 `uf2-dfu.elf`、`uf2-dfu.bin`、`uf2-dfu.hex` 和 map 文件。

- [ ] **步骤 4：运行最终自动化验证**

运行：

```powershell
python Scripts/verify_mh32_migration.py build/Release/uf2-dfu.elf
arm-none-eabi-size build/Release/uf2-dfu.elf
arm-none-eabi-objdump -h build/Release/uf2-dfu.elf
```

预期：脚本退出码 0；Flash/RAM 段全部在约定范围内；BIN 不超过 16384 字节。

- [ ] **步骤 5：检查 HEX 不覆盖应用区**

使用 `arm-none-eabi-objdump -h` 的 LMA 上界证明所有可加载段均低于
`0x08004000`。如果任何段越界，链接或验证必须失败。

- [ ] **步骤 6：整理硬件验证清单**

交付时明确标注以下项目尚需实板：USB 枚举、UF2 复制、DFU 上传/下载、复位跳转
到 `0x08004000` 应用、UID 地址确认和越界写保护。

## 计划自检

- 设计中的芯片型号、Flash/SRAM 容量、Bootloader 和应用边界均有对应任务。
- 厂商库接入、USB 栈保留、备份寄存器、时钟、Flash、UID、向量表均有明确实现点。
- 静态检查、失败验证、完整编译、ELF/BIN/HEX 布局验证均有明确命令和预期结果。
- 无待定项、占位符或未定义的函数签名。
- UID 地址属于兼容性假设，已明确列入实板确认项，不把它作为未经验证的硬件结论。
