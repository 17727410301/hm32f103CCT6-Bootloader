# UF2 引导加载程序教程 - 完整指南

## 目录
1. [什么是 UF2？](#什么是-uf2)
2. [引导加载程序如何工作](#引导加载程序如何工作)
3. [为兼容 UF2 配置项目](#为兼容-uf2-配置项目)
4. [构建你的项目](#构建你的项目)
5. [通过 U 盘烧录固件](#通过-u-盘烧录固件)
6. [迁移你的项目（分步）](#迁移你的项目分步)
7. [高级配置](#高级配置)
8. [故障排查](#故障排查)

---

## 什么是 UF2？

### 概述

**UF2**（USB Flashing Format，USB 烧录格式）是一种简单的文件格式，让你只需把一个文件复制到 U 盘即可更新单片机开发板上的固件——无需特殊工具！

### 主要特性

✅ **无需工具** - 就像使用 U 盘一样拖放即可
✅ **通用** - 跨 Windows、macOS、Linux 工作
✅ **安全** - 引导加载程序在烧录前会校验固件
✅ **用户友好** - 非常适合终端用户（非开发者）
✅ **快速** - 快速的 USB 传输

### 真实示例

当你插入一块带有 UF2 引导加载程序的开发板时：

```
MacBook/Windows/Linux
         ↓
    检测到 USB 设备
         ↓
    挂载为磁盘
         ↓
    /Volumes/BLUEPILL/  （U 盘出现）
         ↓
    复制 firmware.uf2 文件到磁盘
         ↓
    开发板自动检测并烧录
         ↓
    LED 闪烁，完成！✓
```

---

## 引导加载程序如何工作

### 启动序列

```
上电
  ↓
├─ 引导加载程序运行（Flash 起始的 16 KB）
│   ├─ 检查固件有效性
│   ├─ 检查 USB 连接
│   ├─ 若检测到 USB → 启动引导加载程序（U 盘模式）
│   └─ 否则 → 跳转到应用程序代码
│
├─ U 盘模式（引导加载程序）
│   ├─ 作为大容量存储设备呈现
│   ├─ 显示带 "CURRENT.UF2" 文件的文件系统
│   ├─ 用户把新 firmware.uf2 复制到磁盘
│   ├─ 引导加载程序校验并烧录
│   └─ 自动复位以运行新固件
│
└─ 正常模式（应用程序）
    ├─ 运行用户应用程序
    └─ 用户代码位于 0x08004000（偏移 16KB）
```

### 内存布局

```
STM32F103 Flash 映射（共 64KB）
┌─────────────────────────────────┐
│ 0x08000000 - 0x08003FFF（16KB）  │  ← UF2 引导加载程序
│ [请勿修改]                       │
├─────────────────────────────────┤
│ 0x08004000 - 0x0807FFFF（48KB）  │  ← 你的应用程序
│ [你的代码放置于此]               │
└─────────────────────────────────┘
```

### USB 挂载行为

当引导加载程序处于活动状态时：

```
文件系统布局（在 U 盘上可见）：
/
├── INFO_UF2.TXT        # 开发板信息
├── CURRENT.UF2         # 当前固件（只读）
├── INDEX.HTM           # 浏览器链接
├── DETAILS.TXT         # 调试信息
└── （用户把 firmware.uf2 拖放到此处）

当你复制 firmware.uf2 时会发生什么：
1. 开发板通过 USB 接收文件
2. 引导加载程序校验 UF2 头部
3. 引导加载程序检查固件签名
4. Flash 被擦除并重编程
5. CRC 校验
6. 自动复位 → 新固件运行
```

---

## 为兼容 UF2 配置项目

### 前提条件

你的项目需要：

1. **应用程序基地址：0x08004000**
   - 偏移 16KB（引导加载程序大小）
   - 所有代码/数据必须放置于此

2. **链接脚本修改**
   - 将 ORIGIN 设为 0x08004000（而非 0x08000000）

3. **UF2_FAMILY 标识符**
   - 对于 STM32F103：`0x5ee21072`
   - 引导加载程序校验此值以确保兼容性

4. **CMake/构建系统**
   - 生成 UF2 格式输出（而不仅仅是 ELF/BIN）

### 链接脚本示例

以下是如何修改你的链接脚本（`linker.ld`）：

```ld
/* 修改前（原始 - 用于无引导加载程序的直接烧录） */
MEMORY
{
  rom (rx) : ORIGIN = 0x08000000, LENGTH = 64K    /* 错误！ */
  ram (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}

/* 修改后（用于 UF2 引导加载程序） */
MEMORY
{
  rom (rx) : ORIGIN = 0x08004000, LENGTH = 48K    /* 正确！ */
  ram (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}
```

**关键改动：** `ORIGIN = 0x08004000`（偏移 16KB = 0x4000）

---

## 构建你的项目

### 第 1 步：配置 CMakeLists.txt

添加构建后规则以生成 UF2 文件：

```cmake
# 在你的 CMakeLists.txt 中，创建可执行文件之后：

# 生成 UF2 文件的构建后命令
add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD

    # 生成 .bin 文件
    COMMAND ${CMAKE_OBJCOPY} -O binary
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin

    # 生成 .hex 文件
    COMMAND ${CMAKE_OBJCOPY} -O ihex
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex

    # 生成 UF2 文件（需要 uf2conv.py 脚本）
    COMMAND python3 ${CMAKE_SOURCE_DIR}/util/uf2conv.py
            -b 0x08004000
            -c -o ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.uf2
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin

    COMMENT "生成固件文件（.bin、.hex、.uf2）"
)
```

### 第 2 步：安装 UF2 转换工具

```bash
# 复制 uf2conv.py 脚本（随 uf2-stm32f103 提供）
cp /home/chenhao/uf2-stm32f103/util/uf2conv.py /your-project/util/

# 测试它是否可用
python3 util/uf2conv.py --help
```

### 第 3 步：构建并生成 UF2

```bash
# 配置
cmake --preset Debug

# 构建（生成 .elf、.bin、.hex、.uf2）
cmake --build build/Debug

# 输出文件
ls -lh build/Debug/
# -rw------- your-project.elf     （带调试符号）
# -rw------- your-project.bin     （原始二进制）
# -rw------- your-project.hex     （Intel HEX 格式）
# -rw------- your-project.uf2     （UF2 格式 - 那个神奇的文件！）
```

---

## 通过 U 盘烧录固件

### 方法 1：首次（烧录引导加载程序）

你需要一个调试器（ST-Link、J-Link、CMSIS-DAP）来初次安装引导加载程序：

```bash
# 使用 OpenOCD 烧录引导加载程序
openocd -f interface/stlink-v2.cfg \
        -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"

# LED 现在应缓慢闪烁（引导加载程序运行中）
```

或直接使用发布页上的预构建引导加载程序：

```bash
# 下载地址：https://github.com/mmoskal/uf2-stm32f103/releases
# 然后用上面的相同命令烧录
```

### 方法 2：后续更新（U 盘）

一旦引导加载程序安装完成，后续更新就很简单了：

**第 1 步：连接开发板**
```bash
# 将开发板插入 USB（必要时按住启动按钮）
# 开发板应显示为 U 盘
ls -la /Volumes/BLUEPILL/    # macOS
ls -la /media/user/BLUEPILL/ # Linux
资源管理器：BLUEPILL (D:)       # Windows
```

**第 2 步：复制固件**
```bash
# 将 .uf2 文件复制到磁盘
cp build/Debug/your-project.uf2 /Volumes/BLUEPILL/

# 等待开发板自动烧录并复位
# 检查开发板 LED 现在是否在运行你的应用程序代码
```

**第 3 步：验证**
```bash
# 检查磁盘是否消失后又重新出现
# 这表明引导加载程序正在重新编程

# 新固件现在应该正在运行
# 通过 LED 行为、串口输出或应用程序行为来验证
```

### 可视化流程

```
┌──────────────────────────────────────────┐
│  1. 插入带有引导加载程序的开发板          │
│     LED：缓慢脉冲                         │
└──────────────────────────────────────────┘
              ↓
┌──────────────────────────────────────────┐
│  2. U 盘挂载                             │
│     文件：BLUEPILL（或类似名称）         │
└──────────────────────────────────────────┘
              ↓
┌──────────────────────────────────────────┐
│  3. 复制 firmware.uf2 到磁盘             │
│     $ cp app.uf2 /Volumes/BLUEPILL/     │
└──────────────────────────────────────────┘
              ↓
┌──────────────────────────────────────────┐
│  4. 开发板自动检测并烧录                 │
│     开发板：烧录中... LED 熄灭           │
└──────────────────────────────────────────┘
              ↓
┌──────────────────────────────────────────┐
│  5. 自动复位到新固件                     │
│     LED：你的应用程序行为                │
│     U 盘：自动卸载                       │
└──────────────────────────────────────────┘
```

---

## 迁移你的项目（分步）

### 场景：你有一个现有的 STM32F103 项目

以下是让它兼容 UF2 引导加载程序的方法：

### 阶段 1：配置（一次性）

#### 1.1 烧录引导加载程序

```bash
# 下载地址：https://github.com/mmoskal/uf2-stm32f103/releases
# 或自行构建（从 uf2-stm32f103 文件夹）：
cd /home/chenhao/uf2-stm32f103/src
cmake --preset Debug
cmake --build build/Debug

# 使用 ST-Link v2 烧录
openocd -f interface/stlink-v2.cfg \
        -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"

# 验证：LED 应缓慢闪烁
# 开发板应显示为名为 "BLUEPILL"（或类似）的 U 盘
```

#### 1.2 更新你的链接脚本

找到你的链接脚本（通常是 `*.ld` 文件）：

```ld
/* 原始 - 用于无引导加载程序的直接编程 */
MEMORY
{
    rom (rx) : ORIGIN = 0x08000000, LENGTH = 64K
    ram (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}

/* 更新后 - 用于兼容 UF2 引导加载程序 */
MEMORY
{
    rom (rx) : ORIGIN = 0x08004000, LENGTH = 48K    /* 16KB 引导加载程序 + 48KB 应用 = 64KB 总计 */
    ram (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}
```

**重要：** 仅更新 ROM 段的 `ORIGIN` 和 `LENGTH`！

#### 1.3 添加 UF2 系列 ID

在你项目的主头文件（或 config.h）中：

```c
/* 定义 UF2 系列 ID - 标识 STM32F103 */
#define UF2_FAMILY 0x5ee21072
```

这告诉引导加载程序你的固件是用于 STM32F103 的。

### 阶段 2：集成 CMake

#### 2.1 在 CMakeLists.txt 中添加 UF2 生成

```cmake
# 在你的根 CMakeLists.txt 中

cmake_minimum_required(VERSION 3.22)
project(your_project_name)

# ... 你现有的配置 ...

# 创建可执行文件
add_executable(${CMAKE_PROJECT_NAME})

# ... 添加源文件、include 等 ...

# 构建后：生成 UF2 文件
add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD

    # 生成 .bin 文件
    COMMAND ${CMAKE_OBJCOPY} -O binary
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin

    # 生成 .hex 文件（可选，供参考）
    COMMAND ${CMAKE_OBJCOPY} -O ihex
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex

    # 生成 UF2 文件（最重要的一步！）
    COMMAND python3 ${CMAKE_SOURCE_DIR}/util/uf2conv.py
            -b 0x08004000
            -c -o ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.uf2
            ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin

    COMMENT "生成固件文件（.elf、.bin、.hex、.uf2）"
)
```

#### 2.2 获取 UF2 转换工具

```bash
# 从 uf2-stm32f103 项目复制
mkdir -p your-project/util/
cp /home/chenhao/uf2-stm32f103/util/uf2conv.py your-project/util/

# 验证它是否可用
python3 your-project/util/uf2conv.py --help
```

### 阶段 3：测试

#### 3.1 构建你的项目

```bash
# 配置
cmake -B build -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake \
    -DCMAKE_BUILD_TYPE=Release

# 构建
cmake --build build

# 验证输出文件
ls -lh build/
# your_project.elf    （调试符号）
# your_project.bin    （原始二进制）
# your_project.hex    （Intel HEX）
# your_project.uf2    （UF2 格式）← 这就是你需要的！
```

#### 3.2 通过 U 盘烧录

```bash
# 连接开发板（应显示为 U 盘）
# 复制 .uf2 文件
cp build/your_project.uf2 /Volumes/your_project_drive/

# 等待 2-3 秒
# 开发板应自动复位并运行新固件
```

#### 3.3 验证它是否工作

```bash
# 检查 LED 行为
# 检查串口输出（如果使用 UART）
# 检查烧录后 U 盘是否已卸载
```

---

## 高级配置

### 配置选项

#### 设置应用程序基地址

如果你的链接脚本使用了变量，可以通过 CMake 传入：

```cmake
# 在 CMakeLists.txt 中
set(APP_BASE_ADDRESS 0x08004000)  # 为引导加载程序偏移 16KB
set(APP_SIZE 0xC000)              # 48KB（64KB - 16KB 引导加载程序）

# 传递给链接器
target_compile_definitions(your_project PRIVATE
    APP_BASE_ADDRESS=${APP_BASE_ADDRESS}
    APP_SIZE=${APP_SIZE}
)
```

#### 自定义 UF2 系列 ID

不同的开发板使用不同的系列 ID：

```c
// STM32F103（标准）
#define UF2_FAMILY 0x5ee21072

// 如果你使用的是变体：
// STM32F0
#define UF2_FAMILY 0xf42e5a04

// STM32L0
#define UF2_FAMILY 0x202e5833

// 完整列表见 https://github.com/microsoft/uf2
```

#### 多配置

为不同目标构建：

```cmake
# 带条件逻辑的 CMakeLists.txt

if(TARGET_BOARD STREQUAL "BLUEPILL")
    set(APP_BASE_ADDRESS 0x08004000)
    set(UF2_FAMILY_ID 0x5ee21072)
elseif(TARGET_BOARD STREQUAL "CUSTOM")
    set(APP_BASE_ADDRESS 0x08002000)
    set(UF2_FAMILY_ID 0x5ee21072)
endif()
```

### 直接使用 uf2conv.py

你也可以手动使用该转换工具：

```bash
# 将现有的 .bin 转换为 .uf2
python3 util/uf2conv.py -b 0x08004000 -o firmware.uf2 firmware.bin

# 转换并校验（带 -c 标志）
python3 util/uf2conv.py -b 0x08004000 -c -o firmware.uf2 firmware.bin

# 支持的输入格式：
# - .bin（原始二进制）
# - .hex（Intel HEX）
# - .elf（ELF 二进制）
```

---

## 故障排查

### 问题 1：开发板显示为未知设备

**原因：** 引导加载程序未正确安装

**解决方法：**
```bash
# 使用 ST-Link 调试器重新烧录引导加载程序
openocd -f interface/stlink-v2.cfg \
        -f target/stm32f1x.cfg \
        -c "program uf2boot.bin verify reset exit 0x8000000"

# 检查 LED 行为 - 如果引导加载程序正在运行，应缓慢闪烁
```

### 问题 2：U 盘已挂载但复制文件卡住

**原因：** USB 问题或开发板无响应

**解决方法：**
```bash
# 断开并重新连接开发板
# 尝试不同的 USB 数据线
# 连接时按住 BOOT0 按钮以强制进入引导加载程序模式
# 尝试不同的 USB 端口（避免使用 USB 集线器）
```

### 问题 3：开发板显示 U 盘但固件不更新

**原因：** UF2 文件未被识别

**解决方法：**
```bash
# 验证 UF2 文件有效
python3 util/uf2conv.py -o firmware.uf2 firmware.bin

# 检查文件大小（应为合理大小）
ls -lh firmware.uf2

# 确保代码中使用了正确的 UF2_FAMILY ID：
#define UF2_FAMILY 0x5ee21072  // 对于 STM32F103

# 用一份新的副本重试
cp firmware.uf2 /Volumes/BLUEPILL/
```

### 问题 4：烧录后应用程序不运行

**原因：** 链接脚本未更新或应用程序地址错误

**解决方法：**
```bash
# 验证链接脚本中具有正确的 ORIGIN
cat your_linker.ld
# 应显示：ORIGIN = 0x08004000（而非 0x08000000）

# 检查 APP_BASE_ADDRESS 是否为 0x08004000
nm build/your_project.elf | head -20
# 代码应从 0x08004000 开始，而非 0x08000000

# 重新构建并重试
cmake --build build --clean-first
cmake --build build
cp build/your_project.uf2 /Volumes/BLUEPILL/
```

### 问题 5：烧录引导加载程序后 LED 不闪烁

**原因：** 引导加载程序未为你的开发板 LED 配置

**解决方法：**
```bash
# 编辑 src/stm32f103/bluepill/config.h（或你的目标）
#define HAVE_LED 1
#define LED_GPIO_PORT GPIOC    // 检查你的开发板 LED 引脚
#define LED_GPIO_PIN GPIO13
#define LED_OPEN_DRAIN 1

# 重新构建引导加载程序
cmake --build build/Debug

# 再次烧录
openocd -f interface/stlink-v2.cfg \
        -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"
```

### 问题 6：复制到 U 盘时权限被拒绝

**解决方法（Linux）：**
```bash
# 检查权限
mount | grep -i bluepill

# 如果是只读的，卸载后重新挂载
sudo umount /media/user/BLUEPILL
# 然后重新插拔开发板
```

**解决方法（macOS）：**
```bash
# 检查磁盘是否已挂载
mount | grep -i bluepill

# 如果有问题，尝试：
diskutil mount /Volumes/BLUEPILL
```

### 问题 7：构建时找不到 Python3

**解决方法：**
```bash
# 安装 Python 3
# macOS：
brew install python3

# Ubuntu/Debian：
sudo apt-get install python3

# Windows：
# 从 python.org 下载或使用包管理器

# 验证
python3 --version
```

---

## 参考：MSLM 集成示例

Vispek 多光谱液体流量计（MSLM）使用了类似的 UF2 兼容引导加载程序配置：

### MSLM 构建输出

```
build/
├── Vispek-Multi-Spectral-Liquid-Meter.elf    （带调试符号）
├── Vispek-Multi-Spectral-Liquid-Meter.bin    （原始二进制）
├── Vispek-Multi-Spectral-Liquid-Meter.hex    （Intel HEX）
└── Vispek-Multi-Spectral-Liquid-Meter.uf2    （UF2 格式）← 用于引导加载程序
```

### MSLM CMakeLists.txt 模式

```cmake
# 来自 Vispek 项目结构
add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD COMMAND
    ${CMAKE_OBJCOPY} -O binary
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
    POST_BUILD COMMAND
    ${CMAKE_OBJCOPY} -O ihex
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex
)
```

### 如何与 MSLM 一起使用

同样的过程适用：

```bash
# 1. 构建 MSLM
cmake --preset Debug
cmake --build build/Debug

# 2. 通过 U 盘烧录（若引导加载程序已安装）
cp build/Debug/Vispek-Multi-Spectral-Liquid-Meter.uf2 /Volumes/BLUEPILL/

# 3. 等待自动复位并运行新固件
```

---

## 快速参考

### UF2 引导加载程序集成检查清单

- [ ] 已使用 ST-Link 烧录引导加载程序（仅首次）
- [ ] 链接脚本 ORIGIN 设为 `0x08004000`
- [ ] 链接脚本 LENGTH 设为 `0xC000`（48KB）
- [ ] UF2_FAMILY 定义为 `0x5ee21072`
- [ ] CMakeLists.txt 包含 uf2conv.py 命令
- [ ] uf2conv.py 脚本已复制到项目
- [ ] Python3 已安装并可用
- [ ] 构建生成了 `.uf2` 文件
- [ ] 测试：复制 `.uf2` 到 U 盘
- [ ] 固件已在开发板上运行

### 常用命令

```bash
# 构建项目
cmake --preset Debug
cmake --build build/Debug

# 生成 UF2 文件（手动）
python3 util/uf2conv.py -b 0x08004000 -c -o app.uf2 app.bin

# 通过 USB 烧录（引导加载程序安装后）
cp build/Debug/your_project.uf2 /Volumes/BLUEPILL/

# 烧录引导加载程序（首次）
openocd -f interface/stlink-v2.cfg -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"
```

---

## 额外资源

- **UF2 规范：** https://github.com/microsoft/uf2
- **uf2-stm32f103 仓库：** https://github.com/mmoskal/uf2-stm32f103
- **MakeCode Arcade：** https://arcade.makecode.com（使用 UF2）
- **开发板支持列表：** https://github.com/microsoft/uf2/blob/master/README.md

---

**最后更新：** 2026 年 3 月 16 日
**适用项目：** uf2-stm32f103（基于 CMake）
**参考：** Vispek 多光谱液体流量计固件
