/*
 * rdp.h
 *  Установка RDP Level 1 по удержанию кнопки USER (PA0) на STM32F4Discovery.
 *  Опрос/логика построены на прерывании EXTI (PA0).
 */
#ifndef INC_RDP_H_
#define INC_RDP_H_

#include "main.h"

/* --- Настройки --- */
#define RDP_HOLD_TIME_MS    3000   /* удержание кнопки, мс, до установки RDP */
#define RDP_BLINK_ON_MS     1000   /* "все горят" внутри каждой секунды */
#define RDP_BLINK_OFF_MS     100    /* "все гаснут" в конце каждой секунды */

/* Состояния процесса подтверждения */
typedef enum {
    RDP_IDLE = 0,        /* ничего не происходит */
    RDP_COUNTING,        /* кнопка удерживается, ждём 3 сек */
    RDP_INDICATING,      /* идёт мигание-подтверждение 3 секунды */
    RDP_EXECUTING        /* выполняется установка RDP (в конце сброс) */
} RdpState_t;

/* --- API --- */
void rdp_init(void);            /* инициализация (состояние, EXTI уже настроен CubeMX) */
void rdp_check_button(void);    /* вызывать в главном цикле (обработка состояний) */
void rdp_on_exti(void);         /* вызывать из HAL_GPIO_EXTI_Callback */
uint8_t rdp_is_indication_active(void);

#endif /* INC_RDP_H_ */
