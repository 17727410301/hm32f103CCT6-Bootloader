# 示例：将你的项目改造为兼容 UF2 引导加载程序

本文档分步演示如何将一个现有的 STM32F103 项目改造为配合 UF2 引导加载程序工作。

## 示例项目结构

```
my-stm32-project/
├── CMakeLists.txt
├── cmake/
│   ├── gcc-arm-none-eabi.cmake   （工具链）
│   └── STM32F103.cmake            （你的自定义配置）
├── src/
│   ├── main.c
│   ├── system.c
│   └── startup.c
├── linker/
│   └── STM32F103xB_FLASH.ld       （重要：必须更新！）
├── util/
│   └── uf2conv.py                 （从 uf2-stm32f103 复制）
└── build/                         （生成）
    └── my_app.uf2                 （我们想要的那个文件！）
```

---

## 第 1 步：更新链接脚本

### 修改前（直接烧录 Flash - 无引导加载程序）

```ld
/* STM32F103xB_FLASH.ld - 原始 */

/* 定义内存区域 */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 64K
  RAM (rwx)   : ORIGIN = 0x20000000, LENGTH = 20K
}

SECTIONS
{
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
  } > FLASH

  .data : AT (ADDR(.text) + SIZEOF(.text))
  {
    *(.data*)
  } > RAM AT > FLASH

  .bss :
  {
    *(.bss*)
    *(COMMON)
  } > RAM
}
```

### 修改后（用于 UF2 引导加载程序）

```ld
/* STM32F103xB_FLASH.ld - 为 UF2 更新 */

/* 定义内存区域 */
/* 重要：引导加载程序使用起始的 16KB（0x08000000-0x08003FFF）
   应用程序从 0x08004000 开始（偏移 0x4000 字节） */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08004000, LENGTH = 48K    /* ← 已修改！ */
  RAM (rwx)   : ORIGIN = 0x20000000, LENGTH = 20K
}

SECTIONS
{
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
  } > FLASH

  .data : AT (ADDR(.text) + SIZEOF(.text))
  {
    *(.data*)
  } > RAM AT > FLASH

  .bss :
  {
    *(.bss*)
    *(COMMON)
  } > RAM
}
```

**关键改动：**
1. `ORIGIN = 0x08004000`（原为 0x08000000） - 偏移 16KB
2. `LENGTH = 48K`（原为 64K） - 64KB 总计 - 16KB 引导加载程序
3. 其余部分保持不变

---

## 第 2 步：添加 UF2 配置

### 在你的 config.h 或主头文件中：

```c
/* my-stm32-project/src/config.h */

#ifndef CONFIG_H_INCLUDED
#define CONFIG_H_INCLUDED

/* UF2 引导加载程序配置 */
#define UF2_FAMILY 0x5ee21072  /* STM32F103 系列 ID */

/* 你的其他配置 */
#define SYSTEM_CLOCK 72000000  /* 72 MHz */
#define LED_PIN GPIO_PIN_13
#define LED_PORT GPIOC

#endif /* CONFIG_H_INCLUDED */
```

### 在你的代码中验证：

你的代码应包含这个 UF2_FAMILY 定义，以便引导加载程序知道你的固件是兼容的。

---

## 第 3 步：更新 CMakeLists.txt

### 修改前（原始）

```cmake
# CMakeLists.txt - 原始

cmake_minimum_required(VERSION 3.22)
project(my_stm32_project)

# ... 工具链和配置 ...

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    src/main.c
    src/system.c
    src/startup.c
)

target_include_directories(${PROJECT_NAME} PRIVATE
    src/
)

target_link_options(${PROJECT_NAME} PRIVATE
    -T${CMAKE_SOURCE_DIR}/linker/STM32F103xB_FLASH.ld
)
```

### 修改后（支持 UF2）

```cmake
# CMakeLists.txt - 为 UF2 更新

cmake_minimum_required(VERSION 3.22)
project(my_stm32_project)

# ... 工具链和配置（不变） ...

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    src/main.c
    src/system.c
    src/startup.c
)

target_include_directories(${PROJECT_NAME} PRIVATE
    src/
)

target_link_options(${PROJECT_NAME} PRIVATE
    -T${CMAKE_SOURCE_DIR}/linker/STM32F103xB_FLASH.ld
)

# ============================================
# 新增：用于生成 UF2 的构建后命令
# ============================================

# 生成 .bin 文件
add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary
            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin
    COMMENT "生成二进制文件"
)

# 生成 .hex 文件（可选，供参考）
add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex
            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.elf
            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex
    COMMENT "生成 Intel HEX 文件"
)

# 生成 UF2 文件（重要！）
add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD
    COMMAND python3 ${CMAKE_SOURCE_DIR}/util/uf2conv.py
            -b 0x08004000
            -c
            -o ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.uf2
            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin
    COMMENT "生成用于引导加载程序的 UF2 固件文件"
)

# 打印输出文件位置
add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --cyan
            "=== 构建完成 ==="
    COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --green
            "UF2 文件：${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.uf2"
    COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --green
            "BIN 文件：${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin"
    COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --green
            "ELF 文件：${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.elf"
)
```

---

## 第 4 步：复制 UF2 转换工具

```bash
# 从 uf2-stm32f103 项目复制
mkdir -p my-stm32-project/util
cp /home/chenhao/uf2-stm32f103/util/uf2conv.py my-stm32-project/util/

# 验证
ls -la my-stm32-project/util/
# 应显示 uf2conv.py
```

---

## 第 5 步：构建你的项目

### 首次设置

```bash
# 1. 创建构建目录
mkdir -p my-stm32-project/build

# 2. 用 CMake 配置
cd my-stm32-project
cmake -B build \
    -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake \
    -DCMAKE_BUILD_TYPE=Release

# 3. 构建
cmake --build build

# 4. 验证所有文件均已生成
ls -lh build/
# my_stm32_project.elf  （带调试符号）
# my_stm32_project.bin  （原始二进制）
# my_stm32_project.hex  （Intel HEX 格式）
# my_stm32_project.uf2  （UF2 格式）← 你需要的文件！
```

### 后续构建

```bash
# 重新构建（增量）
cd my-stm32-project
cmake --build build

# 清理并重新构建
cmake --build build --clean-first
```

---

## 第 6 步：烧录引导加载程序（仅首次）

这一步需要 STLink v2 或类似的调试器。

```bash
# 获取引导加载程序
cd /home/chenhao/uf2-stm32f103/src
cmake --preset Debug
cmake --build build/Debug

# 烧录到你的开发板
openocd -f interface/stlink-v2.cfg \
        -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"

# 等待几秒，LED 应缓慢脉冲
# 开发板应显示为 U 盘
```

**或者**下载预构建的引导加载程序：
```bash
# 下载地址：https://github.com/mmoskal/uf2-stm32f103/releases
# 解压并使用与上述相同的命令烧录
```

---

## 第 7 步：烧录你的应用程序（通过 U 盘）

现在是最简单的部分 - 不需要特殊工具！

```bash
# 1. 将开发板连接到 USB
# （LED 应缓慢脉冲 - 引导加载程序正在运行）
# （开发板显示为 U 盘）

# 2. 复制你的固件
cp build/my_stm32_project.uf2 /Volumes/BLUEPILL/
# 或在 Linux 上：
cp build/my_stm32_project.uf2 /media/user/BLUEPILL/

# 3. 等待 2-3 秒
# 开发板自动擦除、烧录并复位
# U 盘自动卸载

# 4. 你的应用程序现在正在运行！
```

---

## 完整可运行示例

下面是一个最小的完整示例：

### 项目结构

```
example-app/
├── CMakeLists.txt
├── cmake/
│   └── gcc-arm-none-eabi.cmake
├── src/
│   ├── main.c
│   └── startup.s
├── linker/
│   └── STM32F103xB_FLASH.ld
├── util/
│   └── uf2conv.py
└── build/
```

### 最小 main.c

```c
/* example-app/src/main.c */
#include <stdint.h>

/* LED 配置 */
#define GPIOC_BASE  0x40011000
#define GPIOC_CRH   (*(volatile uint32_t *)(GPIOC_BASE + 0x04))
#define GPIOC_ODR   (*(volatile uint32_t *)(GPIOC_BASE + 0x0C))
#define RCC_APB2ENR (*(volatile uint32_t *)(0x40021000 + 0x18))

void delay(uint32_t count) {
    while (count--) {
        __asm("nop");
    }
}

int main(void) {
    /* 使能 GPIOC 时钟 */
    RCC_APB2ENR |= (1 << 4);

    /* 配置 PC13 为输出（LED） */
    GPIOC_CRH |= (1 << 20);  /* 输出模式 */
    GPIOC_CRH &= ~(3 << 22); /* 推挽 */

    /* 让 LED 永远闪烁 */
    while (1) {
        GPIOC_ODR |= (1 << 13);  /* LED 亮 */
        delay(1000000);

        GPIOC_ODR &= ~(1 << 13); /* LED 灭 */
        delay(1000000);
    }

    return 0;
}
```

### 构建与烧录

```bash
# 设置
cp util/uf2conv.py example-app/util/
cp cmake/gcc-arm-none-eabi.cmake example-app/cmake/

# 构建
cd example-app
cmake -B build -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build

# 验证文件
ls -lh build/
# example-app.uf2    ← 这就是你要烧录的！

# 烧录（安装引导加载程序后）
cp build/example-app.uf2 /Volumes/BLUEPILL/

# 完成！LED 应闪烁
```

---

## 迁移故障排查

### 问题："未生成 UF2 文件"

**检查：**
```bash
# 验证 uf2conv.py 是否存在
ls -la util/uf2conv.py

# 手动测试
python3 util/uf2conv.py -b 0x08004000 -o test.uf2 build/my_app.bin

# 检查 Python 版本
python3 --version
```

### 问题："烧录后应用程序不运行"

**检查链接脚本：**
```bash
# 验证 ORIGIN 是否正确
grep -A2 "MEMORY" linker/STM32F103xB_FLASH.ld
# 应显示：ORIGIN = 0x08004000

# 在 ELF 文件中验证
arm-none-eabi-objdump -h build/my_app.elf | grep -A1 "\.text"
# 应显示以 08004 开头的地址
```

### 问题："开发板显示为未知设备"

**引导加载程序未安装：**
```bash
# 烧录引导加载程序（需要 ST-Link）
cd /home/chenhao/uf2-stm32f103/src
cmake --preset Debug
cmake --build build/Debug
openocd -f interface/stlink-v2.cfg -f target/stm32f1x.cfg \
        -c "program build/Debug/uf2boot.bin verify reset exit 0x8000000"
```

---

## 从 Makefile 项目迁移

如果你有一个现有的基于 Makefile 的项目：

### 第 1 步：保存链接脚本

```bash
cp your_project/Makefile_FLASH.ld your_project/linker/STM32F103xB_FLASH.ld
```

### 第 2 步：为 UF2 更新链接脚本

```bash
# 编辑链接脚本：
# 将 ORIGIN 从 0x08000000 改为 0x08004000
# 将 LENGTH 从 64K 改为 48K

sed -i 's/0x08000000/0x08004000/g' your_project/linker/STM32F103xB_FLASH.ld
sed -i 's/64K/48K/g' your_project/linker/STM32F103xB_FLASH.ld
```

### 第 3 步：创建 CMakeLists.txt

使用上方 "第 3 步" 中的模板。

### 第 4 步：复制 util 脚本

```bash
cp /home/chenhao/uf2-stm32f103/util/uf2conv.py your_project/util/
```

### 第 5 步：构建并测试

```bash
cd your_project
cmake -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake
cmake --build build

# 验证 .uf2 文件存在
ls build/*.uf2
```

---

## 参考命令

```bash
# 构建你的项目
cmake --build build

# 手动生成 UF2
python3 util/uf2conv.py -b 0x08004000 -c -o app.uf2 build/app.bin

# 通过 U 盘烧录
cp build/app.uf2 /Volumes/BLUEPILL/

# 烧录引导加载程序（首次，需要 ST-Link）
openocd -f interface/stlink-v2.cfg -f target/stm32f1x.cfg \
        -c "program uf2boot.bin verify reset exit 0x8000000"

# 验证架构
file build/app.elf
# 输出：ELF 32-bit LSB executable, ARM, EABI5 version 1

# 检查符号表
arm-none-eabi-nm build/app.elf | grep "T main"
# 输出：08004xxx T main  （地址应以 08004 开头）
```

---

## 总结

改造为 UF2 引导加载程序需要：

1. ✅ 更新链接脚本（ORIGIN → 0x08004000，LENGTH → 48K）
2. ✅ 在代码中定义 UF2_FAMILY（0x5ee21072）
3. ✅ 添加 CMake 构建后命令
4. ✅ 复制 uf2conv.py 工具
5. ✅ 烧录引导加载程序一次（需要 ST-Link）
6. ✅ 构建你的项目（生成 .uf2）
7. ✅ 通过 U 盘烧录（复制 .uf2 文件）

初始设置完成后，烧录就像复制一个文件一样简单！

---

**有问题？** 详见 `UF2_BOOTLOADER_TUTORIAL.md` 了解详细解释。
