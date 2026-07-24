#include "mh32f10x_bkp.h"   // 包含 MH32 备份寄存器(BKP)外设库头文件：提供 BKP_WriteBackupRegister / BKP_ReadBackupRegister 等接口
#include "mh32f10x_pwr.h"   // 包含电源(PWR)控制库头文件：提供 PWR_BackupAccessCmd，用于使能对备份域的写访问
#include "mh32f10x_rcc.h"   // 包含复位与时钟(RCC)控制库头文件：提供 RCC_APB1PeriphClockCmd，用于开启 PWR/BKP 外设时钟

#include "backup.h"          // 包含本模块的头文件：声明 enum BackupRegister 枚举与 backup_read / backup_write 函数原型

/* 备份寄存器映射表：把本模块的枚举序号映射到芯片实际的备份数据寄存器(DR) */
/* 每个 32 位逻辑寄存器需要占用两个 16 位的物理备份寄存器来存储，因此这里成对列出 */
static const uint16_t backup_registers[] = {
    BKP_DR1, BKP_DR2, BKP_DR3, BKP_DR4, BKP_DR5,   // 逻辑寄存器 0 的低 16 位 .. 逻辑寄存器 2 的高 16 位（共 5 个逻辑寄存器 = 10 个物理寄存器）
    BKP_DR6, BKP_DR7, BKP_DR8, BKP_DR9, BKP_DR10,  // 逻辑寄存器 3、4 的 4 个物理寄存器（继续成对映射）
};

/* 内部辅助函数：使能备份域访问。写备份寄存器前必须打开 PWR、BKP 时钟并解除写保护 */
static void backup_enable_access(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);  // 开启 APB1 总线上的 PWR 与 BKP 外设时钟，否则无法访问这两个模块
    PWR_BackupAccessCmd(ENABLE);                                              // 置位 PWR_CR 的 DBP 位，解除对备份域寄存器(RTC/BKP)的写保护
}

/* 向指定逻辑备份寄存器写入一个 32 位值（拆分为两个 16 位物理寄存器存储） */
void backup_write(enum BackupRegister reg, uint32_t value)
{
    const unsigned index = (unsigned)reg * 2U;                                  // 将逻辑寄存器序号乘以 2，得到其低 16 位对应的物理寄存器在表中的下标
    if (index + 1U >= (sizeof(backup_registers) / sizeof(backup_registers[0]))) {  // 越界检查：若低/高两个物理寄存器下标超出映射表范围，则拒绝写入
        return;                                                                 // 下标越界，直接返回，避免访问非法的备份寄存器
    }

    backup_enable_access();                                                     // 调用辅助函数，确保 PWR/BKP 时钟已开且写保护已解除
    BKP_WriteBackupRegister(backup_registers[index], (uint16_t)value);          // 把 32 位值的低 16 位写入下标 index 对应的物理备份寄存器
    BKP_WriteBackupRegister(backup_registers[index + 1U],                       // 把 32 位值的高 16 位写入下标 index+1 对应的物理备份寄存器
                            (uint16_t)(value >> 16U));                          // 将 value 右移 16 位取出高 16 位，并截断为 uint16_t 后写入
}

/* 从指定逻辑备份寄存器读取一个 32 位值（由两个 16 位物理寄存器拼回） */
uint32_t backup_read(enum BackupRegister reg)
{
    const unsigned index = (unsigned)reg * 2U;                                  // 将逻辑寄存器序号乘以 2，得到其低 16 位对应的物理寄存器在表中的下标
    if (index + 1U >= (sizeof(backup_registers) / sizeof(backup_registers[0]))) {  // 越界检查：若低/高两个物理寄存器下标超出映射表范围，则视为无效
        return 0U;                                                              // 下标越界，返回 0，表示读取到一个空的/无效的备份值
    }

    backup_enable_access();                                                     // 调用辅助函数，确保 PWR/BKP 时钟已开且可访问备份域（读也需先使能时钟）
    const uint32_t value = BKP_ReadBackupRegister(backup_registers[index])      // 读取低 16 位物理寄存器，作为返回值的低半部分
                         | ((uint32_t)BKP_ReadBackupRegister(                    // 读取高 16 位物理寄存器，将其提升为 32 位后
                                backup_registers[index + 1U]) << 16U);          // 左移 16 位拼到高半部分，并与低半部分按位或合并成完整 32 位值
    return value;                                                               // 返回拼接后的 32 位备份寄存器值
}
