/*
 * app_jump.h
 * ============================================================================
 *  Задача 2 — собственная передача управления второй программе (Sector 10).
 *
 *  Раскладка Flash (F407VGT6, 1 МБ) — ПОДТВЕРЖДЕНА скриншотом CubeProgrammer:
 *    App1 (текущая) : 0x08000000 .. 0x080BFFFF  (768 КБ, Sectors 0..9)
 *    App2 (цель)    : 0x080C0000 .. 0x080DFFFF  (128 КБ, Sector 10)
 *    Журнал сбросов : 0x080E0000 .. 0x080FFFFF  (128 КБ, Sector 11)
 * ============================================================================
 */
#ifndef INC_APP_JUMP_H_
#define INC_APP_JUMP_H_

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

#define APP2_BASE_ADDR   0x080C0000UL    /* Sector 10 — вторая программа */
#define APP2_END_ADDR    0x080E0000UL    /* стык с журналом (не включая) */

bool AppJump_IsValid(void);      /* есть ли там валидная программа */
void AppJump_ToApp2(void);       /* прыжок; не возвращается */

#endif /* INC_APP_JUMP_H_ */
