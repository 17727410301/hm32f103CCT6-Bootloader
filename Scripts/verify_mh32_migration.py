#!/usr/bin/env python3
"""检查 MH32F103ACCT6 Bootloader 的静态迁移契约。"""

from __future__ import annotations

import sys
import re
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]

REQUIRED_TEXT = {
    "src/mh32f103/config.h": (
        "#define APP_BASE_ADDRESS 0x08004000UL",
        "#define FLASH_END_ADDRESS 0x08040000UL",
        "#define FLASH_SIZE_OVERRIDE 0x40000UL",
        "#define FLASH_PAGE_SIZE 1024UL",
    ),
    "src/mh32f103/mh32f103_bootloader.ld": (
        "ORIGIN = 0x08000000, LENGTH = 16K",
        "ORIGIN = 0x20000000, LENGTH = 64K",
    ),
    "CMakePresets.json": ('\"TARGET\": \"MH32F103ACCT6\"',),
    "CMakeLists.txt": (
        "mh32f10x_rcc.c",
        "mh32f10x_gpio.c",
        "mh32f10x_flash.c",
        "mh32f10x_pwr.c",
        "mh32f10x_bkp.c",
        "USE_STDPERIPH_DRIVER",
    ),
    "src/mh32f103/mh32f10x_conf.h": (
        "#define assert_param(expr) ((void)0)",
    ),
    "src/mh32f103/target_mh32f103.c": (
        "RCC_PLLConfig(RCC_PLLSource_HSE_Div1, RCC_PLLMul_9)",
        "RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_1Div5)",
        "FLASH_ErasePage",
        "FLASH_ProgramHalfWord",
        "FLASH_END_ADDRESS",
        "SCB->VTOR = APP_BASE_ADDRESS",
    ),
    "src/mh32f103/backup.c": (
        "BKP_WriteBackupRegister",
        "BKP_ReadBackupRegister",
        "PWR_BackupAccessCmd(ENABLE)",
    ),
}

FORBIDDEN_TEXT = {
    "src/mh32f103/target_mh32f103.c": (
        "static uint32_t erased_page",
    ),
}


def verify_required_text() -> list[str]:
    """返回所有缺失文件或缺失文本。"""
    errors: list[str] = []
    for relative_path, required_items in REQUIRED_TEXT.items():
        path = ROOT / relative_path
        if not path.is_file():
            errors.append(f"{relative_path} 不存在")
            continue

        content = path.read_text(encoding="utf-8")
        for required in required_items:
            if required not in content:
                errors.append(f"{relative_path} 缺少: {required}")
    for relative_path, forbidden_items in FORBIDDEN_TEXT.items():
        path = ROOT / relative_path
        if not path.is_file():
            continue
        content = path.read_text(encoding="utf-8")
        for forbidden in forbidden_items:
            if forbidden in content:
                errors.append(f"{relative_path} 包含禁止实现: {forbidden}")
    return errors


def run_tool(arguments: list[str]) -> tuple[str, str | None]:
    """运行交叉工具链命令，返回标准输出和可选错误。"""
    try:
        result = subprocess.run(
            arguments,
            cwd=ROOT,
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
    except FileNotFoundError:
        return "", f"找不到工具: {arguments[0]}"

    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip()
        return "", f"命令失败 ({result.returncode}): {' '.join(arguments)}: {detail}"
    return result.stdout, None


def verify_hex(hex_path: Path) -> tuple[list[str], str]:
    """校验 Intel HEX 校验和及所有数据记录的绝对地址。"""
    errors: list[str] = []
    upper_address = 0
    lowest_address: int | None = None
    highest_address: int | None = None

    try:
        lines = hex_path.read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError) as exc:
        return [f"无法读取 HEX {hex_path}: {exc}"], ""

    for line_number, line in enumerate(lines, start=1):
        if not line.startswith(":"):
            errors.append(f"HEX 第 {line_number} 行缺少冒号")
            continue
        try:
            record = bytes.fromhex(line[1:])
        except ValueError:
            errors.append(f"HEX 第 {line_number} 行不是有效十六进制记录")
            continue
        if len(record) < 5 or len(record) != record[0] + 5:
            errors.append(f"HEX 第 {line_number} 行长度错误")
            continue
        if sum(record) & 0xFF:
            errors.append(f"HEX 第 {line_number} 行校验和错误")
            continue

        byte_count = record[0]
        offset = (record[1] << 8) | record[2]
        record_type = record[3]
        data = record[4:4 + byte_count]
        if record_type == 0x00:
            start = upper_address + offset
            end = start + byte_count
            lowest_address = start if lowest_address is None else min(lowest_address, start)
            highest_address = end if highest_address is None else max(highest_address, end)
            if not (0x08000000 <= start and end <= 0x08004000):
                errors.append(
                    f"HEX 数据记录越过 Bootloader 区域: 0x{start:08X}..0x{end - 1:08X}"
                )
        elif record_type == 0x02 and byte_count == 2:
            upper_address = int.from_bytes(data, "big") << 4
        elif record_type == 0x04 and byte_count == 2:
            upper_address = int.from_bytes(data, "big") << 16

    if lowest_address is None or highest_address is None:
        errors.append("HEX 不包含数据记录")
        return errors, ""
    return errors, (
        f"HEX 数据地址: 0x{lowest_address:08X}..0x{highest_address - 1:08X}"
    )


def verify_elf(elf_path: Path) -> tuple[list[str], str]:
    """检查 ELF 段、MH32 符号、BIN 大小和产物新鲜度。"""
    errors: list[str] = []
    report: list[str] = []
    if not elf_path.is_file():
        return [f"ELF 不存在: {elf_path}"], ""

    source_paths = [
        ROOT / "CMakeLists.txt",
        ROOT / "CMakePresets.json",
        ROOT / "src/mh32f103/config.h",
        ROOT / "src/mh32f103/backup.c",
        ROOT / "src/mh32f103/target_mh32f103.c",
    ]
    newest_source = max(path.stat().st_mtime for path in source_paths)
    if elf_path.stat().st_mtime < newest_source:
        errors.append("ELF 早于 MH32 迁移源码，请先执行全新构建")

    objdump_output, error = run_tool(["arm-none-eabi-objdump", "-h", str(elf_path)])
    if error:
        return errors + [error], ""

    section_pattern = re.compile(
        r"^\s*\d+\s+(\S+)\s+([0-9a-fA-F]{8})\s+"
        r"([0-9a-fA-F]{8})\s+([0-9a-fA-F]{8})\s+"
    )
    section_lines = objdump_output.splitlines()
    saw_text_at_flash_base = False
    for index, line in enumerate(section_lines):
        match = section_pattern.match(line)
        if not match:
            continue
        name, size_text, vma_text, lma_text = match.groups()
        size = int(size_text, 16)
        vma = int(vma_text, 16)
        lma = int(lma_text, 16)
        flags = section_lines[index + 1] if index + 1 < len(section_lines) else ""
        if "ALLOC" not in flags or size == 0:
            continue

        if name == ".text" and vma == 0x08000000:
            saw_text_at_flash_base = True

        if 0x08000000 <= vma < 0x08004000:
            if vma + size > 0x08004000:
                errors.append(f"段 {name} 越过 Bootloader 上界: 0x{vma + size:08X}")
        elif 0x20000000 <= vma < 0x20010000:
            if vma + size > 0x20010000:
                errors.append(f"段 {name} 越过 SRAM 上界: 0x{vma + size:08X}")
        else:
            errors.append(f"ALLOC 段 {name} 的 VMA 不在允许范围: 0x{vma:08X}")

        if "LOAD" in flags and lma != 0:
            if not (0x08000000 <= lma and lma + size <= 0x08004000):
                errors.append(f"可加载段 {name} 的 LMA 越界: 0x{lma:08X}")

    if not saw_text_at_flash_base:
        errors.append(".text 未从 0x08000000 开始")

    nm_output, error = run_tool(["arm-none-eabi-nm", str(elf_path)])
    if error:
        errors.append(error)
    else:
        for symbol in (
            "target_clock_setup",
            "RCC_PLLConfig",
            "FLASH_ProgramHalfWord",
            "BKP_WriteBackupRegister",
        ):
            if not re.search(rf"\b{re.escape(symbol)}$", nm_output, re.MULTILINE):
                errors.append(f"ELF 缺少 MH32 迁移符号: {symbol}")

    bin_path = elf_path.with_suffix(".bin")
    if not bin_path.is_file():
        errors.append(f"BIN 不存在: {bin_path}")
    else:
        bin_size = bin_path.stat().st_size
        report.append(f"BIN 大小: {bin_size} 字节 / 16384 字节")
        if bin_size > 16384:
            errors.append(f"BIN 超过 16 KiB: {bin_size} 字节")
        if bin_path.stat().st_mtime < elf_path.stat().st_mtime:
            errors.append("BIN 早于 ELF，请重新生成发布产物")

    hex_path = elf_path.with_suffix(".hex")
    if not hex_path.is_file():
        errors.append(f"HEX 不存在: {hex_path}")
    else:
        hex_errors, hex_report = verify_hex(hex_path)
        errors.extend(hex_errors)
        if hex_report:
            report.append(hex_report)
        if hex_path.stat().st_mtime < elf_path.stat().st_mtime:
            errors.append("HEX 早于 ELF，请重新生成发布产物")

    size_output, error = run_tool(["arm-none-eabi-size", str(elf_path)])
    if error:
        errors.append(error)
    else:
        report.append(size_output.strip())

    return errors, "\n".join(report)


def main() -> int:
    errors = verify_required_text()
    report = ""
    if len(sys.argv) > 2:
        errors.append("用法: verify_mh32_migration.py [bootloader.elf]")
    elif len(sys.argv) == 2:
        elf_path = Path(sys.argv[1])
        if not elf_path.is_absolute():
            elf_path = ROOT / elf_path
        elf_errors, report = verify_elf(elf_path.resolve())
        errors.extend(elf_errors)

    if errors:
        for error in errors:
            print(f"错误: {error}")
        return 1

    print("MH32F103ACCT6 静态迁移契约检查通过")
    if report:
        print("MH32F103ACCT6 ELF 与镜像布局检查通过")
        print(report)
    return 0


if __name__ == "__main__":
    sys.exit(main())
