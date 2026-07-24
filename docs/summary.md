# 构建总结：uf2-stm32f103

## 遇到的问题

在尝试构建 `uf2-stm32f103` 引导加载程序项目时，最初的命令执行失败：

```bash
cd /home/chenhao/uf2-stm32f103 && make clean && make
```

**错误信息：**
```
make: *** No rule to make target 'clean'.  Stop.
```

### 根本原因

项目的 `Makefile` 位于 `src/` 子目录中，而非根目录。在根目录下运行 `make` 会因该位置没有 Makefile 而失败。

## 解决方案

### 第 1 步：确定正确的构建位置

定位实际的 Makefile：
```bash
find . -name "Makefile" -o -name "makefile"
# 输出：
# ./src/Makefile
# ./src/blink/Makefile
```

### 第 2 步：从正确的目录构建

进入 `src/` 目录并执行构建：
```bash
cd /home/chenhao/uf2-stm32f103/src && make clean && make
```

### 第 3 步：构建完成

构建成功，产物如下：

**构建产物：**
- `uf2boot.elf`（404 KB）- 带调试符号的可执行文件
- `uf2boot.bin`（16 KB）- 可直接烧录的二进制固件
- `uf2boot.map`（136 KB）- 符号映射文件

**构建统计：**
```
Text: 11304 bytes
Data: 40 bytes
BSS: 4120 bytes
Total: 15464 bytes (0x3c68)
```

### 轻微警告

编译过程中出现了几个非关键性的警告：
- `libopencm3` 库中的预处理器可移植性警告（无害）
- `stm32f103/target_stm32f103.c:86` 中的未使用函数警告（`sleep_us`）

这些警告不影响功能，在嵌入式项目中很常见。

## 关键要点

1. **总是先检查项目结构** - Makefile 可能不在根目录
2. **阅读 README 文件** - README.md 中包含的构建说明本可立即提供指引
3. **依赖处理** - 构建系统会在需要时自动拉取并编译子模块（libopencm3）
4. **构建目标** - 默认目标为 "BLUEPILL" 开发板（STM32F103 通用开发板，LED 位于 PC13）

## 后续步骤

要将引导加载程序烧录到开发板，使用：
```bash
make OOCD_INTERFACE=interface/stlink-v2.cfg flash
```

（需要 OpenOCD 和 STLink v2 调试器）
