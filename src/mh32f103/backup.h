#ifndef BACKUP_H_INCLUDED
#define BACKUP_H_INCLUDED

#include <stdint.h>

enum BackupRegister {
    BKP0 = 0,
    BKP1,
    BKP2,
    BKP3,
    BKP4,
};

void backup_write(enum BackupRegister reg, uint32_t value);
uint32_t backup_read(enum BackupRegister reg);

#endif
