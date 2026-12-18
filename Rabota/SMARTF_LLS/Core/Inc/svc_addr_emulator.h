/* svc_addr_emulator.h — режим диагностики: включение адресов и сканирование */
#ifndef SVC_ADDR_EMULATOR_H
#define SVC_ADDR_EMULATOR_H

#include "lls_common.h"

void    svc_emul_init(void);

/* 1 — адрес включён (EMPTY -> OURS). Живой датчик (BUSY) занять нельзя. */
uint8_t svc_emul_enable(uint8_t addr);
void    svc_emul_disable(uint8_t addr);
void    svc_emul_disable_all(void);
void    svc_emul_set_value(uint8_t addr, uint16_t N, int8_t T, uint8_t F);

/* слушать шину ms и напечатать итог; вызывается из консоли */
void    svc_emul_scan(uint32_t ms);

#endif /* SVC_ADDR_EMULATOR_H */
