# UF2 引导加载程序 - 完整文档索引

欢迎！本文件夹包含了你理解和使用的 STM32F103 UF2 引导加载程序所需的全部内容。

## 📚 文档文件

### 1. **UF2_BOOTLOADER_TUTORIAL.md** - 从这里开始！
   - **内容涵盖：**
     - 什么是 UF2？（通俗讲解）
     - 引导加载程序的内部工作原理
     - 内存布局与 U 盘行为
     - 分步烧录指南
     - 故障排查指南
     - 高级配置选项

   - **最适合：** 理解 UF2 基础并开始上手

   - **阅读时长：** 20-30 分钟

   - **关键章节：**
     - 什么是 UF2？
     - 引导加载程序如何工作
     - 通过 U 盘烧录固件
     - 故障排查

### 2. **EXAMPLE_PROJECT_SETUP.md** - 实践指南
   - **内容涵盖：**
     - 分步项目迁移
     - 修改前/后的代码示例
     - 完整可运行示例
     - CMakeLists.txt 模板
     - 链接脚本修改
     - 构建命令

   - **最适合：** 将你现有的项目改造为兼容 UF2

   - **阅读时长：** 15-20 分钟（外加实现时间）

   - **关键章节：**
     - 更新链接脚本
     - 修改 CMakeLists.txt
     - 构建与烧录
     - 迁移故障排查

### 3. **CMAKE_CONVERSION_SUMMARY.md**
   - **内容涵盖：**
     - 从 Makefile 迁移到 CMake
     - 新的文件结构
     - 构建架构
     - IDE 集成
     - 与原系统的对比

   - **最适合：** 理解 CMake 构建系统

   - **阅读时长：** 15 分钟

### 4. **README.md** - 项目概览
   - 原始项目文档
   - 引导加载程序安装的快速参考
   - 构建说明

---

## 🎯 快速上手（5 分钟）

### 如果你只想烧录固件：

1. **烧录引导加载程序一次（需要 ST-Link 调试器）：**
   ```bash
   openocd -f interface/stlink-v2.cfg -f target/stm32f1x.cfg \
           -c "program uf2boot.bin verify reset exit 0x8000000"
   ```

2. **将开发板连接到 USB**
   - 开发板显示为 U 盘
   - LED 缓慢闪烁（引导加载程序运行中）

3. **复制固件文件**
   ```bash
   cp your_app.uf2 /Volumes/BLUEPILL/
   ```

4. **完成！**
   - 开发板自动检测并烧录
   - 新固件开始运行

---

## 📖 按使用场景的阅读指南

### “我想理解 UF2”
```
阅读顺序：
1. UF2_BOOTLOADER_TUTORIAL.md（章节：什么是 UF2？、引导加载程序如何工作）
2. README.md（快速概览）
```

### “我想把固件烧录到开发板”
```
阅读顺序：
1. UF2_BOOTLOADER_TUTORIAL.md（章节：通过 U 盘烧录固件）
2. UF2_BOOTLOADER_TUTORIAL.md（章节：故障排查）
```

### “我想把项目改造为使用 UF2”
```
阅读顺序：
1. EXAMPLE_PROJECT_SETUP.md（从入门到完成的指南）
2. UF2_BOOTLOADER_TUTORIAL.md（用于详细解释）
3. UF2_BOOTLOADER_TUTORIAL.md（章节：高级配置）
```

### “我有构建/编译问题”
```
阅读：
1. EXAMPLE_PROJECT_SETUP.md（章节：迁移故障排查）
2. UF2_BOOTLOADER_TUTORIAL.md（章节：故障排查）
3. CMAKE_CONVERSION_SUMMARY.md（如果使用 CMake）
```

### “我想与 MSLM（Vispek）项目集成”
```
阅读顺序：
1. UF2_BOOTLOADER_TUTORIAL.md（章节：参考：MSLM 集成示例）
2. EXAMPLE_PROJECT_SETUP.md（用于遵循的模式）
```

---

## 🔑 核心概念

### 内存布局
```
STM32F103 Flash（共 64KB）
├─ 0x08000000 - 0x08003FFF（16KB）：UF2 引导加载程序
└─ 0x08004000 - 0x0807FFFF（48KB）：你的应用程序
```

### UF2 工作流
```
你的项目
    ↓
生成 .uf2 文件
    ↓
复制到 U 盘
    ↓
开发板自动烧录
    ↓
新固件运行
```

### 构建流程
```
源代码（.c 文件）
    ↓
编译 → 目标文件
    ↓
链接 → .elf 文件（调试）
    ↓
转换 → .bin（二进制）
    ↓
转换 → .uf2（UF2 格式）
    ↓
复制到 U 盘 ✓
```

---

## 🛠️ 所需工具

### 用于烧录引导加载程序（首次）
- ST-Link v2 调试器（或 J-Link、CMSIS-DAP）
- OpenOCD
- Arm GCC 工具链

### 用于烧录固件（后续）
- USB 数据线
- 仅此而已！✓

### 用于开发
- CMake（3.22+）
- Ninja（推荐）
- Python 3
- Arm GCC 工具链
- 文本编辑器/IDE

---

## 📋 文件检查清单

改造项目时，你需要：

- [ ] 链接脚本已为 UF2 更新（ORIGIN = 0x08004000）
- [ ] 已定义 UF2_FAMILY（STM32F103 为 0x5ee21072）
- [ ] CMakeLists.txt 中包含 uf2conv.py 命令
- [ ] 已将 uf2conv.py 复制到项目
- [ ] 已安装 Python 3
- [ ] 已烧录引导加载程序（仅首次）

---

## 🔗 外部资源

- **UF2 规范：** https://github.com/microsoft/uf2
- **uf2-stm32f103 仓库：** https://github.com/mmoskal/uf2-stm32f103
- **MakeCode Arcade：** https://arcade.makecode.com
- **Family ID 列表：** https://github.com/microsoft/uf2#board-family-ids

---

## ❓ 常见问题

### Q：每次都需要 ST-Link 吗？
**A：** 不需要！仅用于首次安装引导加载程序。之后使用 U 盘即可。

### Q：我能退回直接烧录方式吗？
**A：** 可以，但你需要在链接脚本中恢复原始的固件位置（0x08000000）。

### Q：如果引导加载程序丢失了怎么办？
**A：** 用 ST-Link 重新烧录一次即可。你的应用程序不会受影响。

### Q：UF2 比直接烧录慢吗？
**A：** 略慢一点，但用户体验更好。

### Q：我可以使用不同的开发板目标吗？
**A：** 可以！BLUEPILL、MAPLEMINI、STLINK、PXT32、JACDAC 均受支持。

### Q：如何判断开发板处于引导加载程序模式？
**A：** LED 缓慢闪烁，开发板显示为 U 盘。

---

## 📞 故障排查快速链接

| 问题 | 解决方法 |
|---------|----------|
| 开发板显示为未知设备 | 见故障排查：问题 1 |
| 复制文件到 U 盘卡住 | 见故障排查：问题 2 |
| 固件不更新 | 见故障排查：问题 3 |
| 应用程序不运行 | 见故障排查：问题 4 |
| LED 不闪烁 | 见故障排查：问题 5 |
| 权限被拒绝 | 见故障排查：问题 6 |
| 找不到 Python | 见故障排查：问题 7 |

---

## 🎓 学习路径

**初学者：**
1. 阅读 UF2_BOOTLOADER_TUTORIAL.md（什么是 UF2？）
2. 烧录一个预构建的引导加载程序
3. 复制一个测试用的 .uf2 文件到开发板
4. 成功！✓

**中级：**
1. 阅读 EXAMPLE_PROJECT_SETUP.md（全部章节）
2. 更新你的链接脚本
3. 添加 CMake 构建后命令
4. 构建并烧录你的项目
5. 成功！✓

**高级：**
1. 阅读 UF2_BOOTLOADER_TUTORIAL.md（高级配置）
2. 针对你的具体开发板进行定制
3. 实现高级功能
4. 集成到你的 CI/CD 流水线

---

## 📝 版本信息

- **UF2 引导加载程序版本：** v2.1.1
- **STM32 目标：** STM32F103
- **支持的目标：** BLUEPILL、MAPLEMINI、STLINK、PXT32、JACDAC
- **文档更新日期：** 2026 年 3 月 16 日

---

## 🤝 贡献

本文档覆盖了主要使用场景。如果你发现：
- 缺失的信息
- 令人困惑的章节
- 错误或笔误
- 新的边界情况

欢迎反馈或提出改进建议！

---

## 📜 许可

本项目中的所有文档和代码按原样提供，可用于教育和商业用途。

---

## 后续步骤

**选择你的路径：**

1. **只想烧录？** → 见 UF2_BOOTLOADER_TUTORIAL.md（烧录固件章节）

2. **正在迁移一个项目？** → 见 EXAMPLE_PROJECT_SETUP.md（完整指南）

3. **想全面理解？** → 按序阅读所有文档

4. **遇到问题？** → 跳到相关的故障排查章节

---

**烧录愉快！🚀**
