/**
  ******************************************************************************
  * @file    reset_cause.h
  * @brief   Числовой журнал причин сброса в Sector 11 (0x080E0000).
  *
  *  Формат записи (16 байт, Little-Endian):
  *    offset 0 : uint32  magic        0x52535446 ('RSTF')
  *    offset 4 : uint32  boot_count   счётчик сбросов (нарастающий)
  *    offset 8 : uint16  reset_flags  RCC->CSR & 0x1FFFFFFF
  *    offset 10: uint16  boot_version BOOT_FW_VERSION
  *    offset 12: uint32  tick_ms      HAL_GetTick() на момент записи
  *
  *  Слоты по 32 байта: 4096 слотов в 128 КБ. Хранится последние N сбросов.
  *  Поиск свободного слота: первый слот, где первые 4 байта == 0xFFFFFFFF.
  ******************************************************************************
  */
#ifndef RESET_CAUSE_H
#define RESET_CAUSE_H

#include <stdint.h>
#include <stdbool.h>

#define RESET_RECORD_MAGIC      (0x52535446UL)   /* 'RSTF' */
#define RESET_RECORD_SIZE       (32u)            /* байт на слот */
#define RESET_RECORD_MAX        (32u)            /* сколько записей реально храним */

typedef struct {
    uint32_t magic;
    uint32_t boot_count;
    uint16_t reset_flags;
    uint16_t boot_version;
    uint32_t tick_ms;
    uint32_t reserved[3];       /* 12 байт добивки до 32 */
} ResetRecord_t;

/* Человекочитаемая категория последнего сброса ---------------------------- */
typedef enum {
    RESET_KIND_POWER_ON = 0,    /* POR/PDR: холодный старт                      */
    RESET_KIND_PIN      = 1,    /* NRST: внешний сброс кнопкой/прог рамматором  */
    RESET_KIND_SOFTWARE = 2,    /* SFTRSTF: программный сброс (NVIC_SystemReset) */
    RESET_KIND_IWDG     = 3,    /* IWDGRSTF: сторожевой таймер                  */
    RESET_KIND_WWDG     = 4,    /* WWDGRSTF: оконный watchdog                   */
    RESET_KIND_LOW_POWER= 5,    /* LPWRRSTF: выход из низкого энергопотребления */
    RESET_KIND_BOR      = 6,    /* BORRSTF: brown-out reset                     */
    RESET_KIND_UNKNOWN  = 7
} ResetKind_t;

uint32_t ResetCause_GetBootCount(void);
/**
  * @brief Прочитать и очистить RCC->CSR. Вызвать ОДИН РАЗ сразу после
  *        HAL_Init() + SystemClock_Config(), до всей периферии.
  * @param p_flags Если не NULL — сохраняет сырое значение RCC->CSR.
  */
void ResetCause_Detect(uint32_t *p_flags);

/**
  * @brief Категория сброса по считанным flags.
  */
ResetKind_t ResetCause_GetKind(void);

/**
  * @brief Вернуть последнее сохранённое значение флагов (без чтения RCC).
  */
uint32_t ResetCause_GetFlags(void);

/**
  * @brief Записать новую запись в Sector 11 (наращивает boot_count).
  * @retval true  — запись удалась
  * @retval false — стирание/запись не удались
  */
bool ResetCause_SaveToFlash(void);

/**
  * @brief Прочитать последнюю (самую свежую) запись из журнала.
  * @retval true  — запись найдена и magic корректен
  */
bool ResetCause_ReadLast(ResetRecord_t *out);

/**
  * @brief Мигнуть LED по категории сброса (Red — POR/NRST, Green — IWDG,
  *        Yellow — SW, Blue — остальные). Блокирующая ~1.5 с.
  */
void ResetCause_ShowLed(void);

/**
  * @brief Очистить журнал: стереть Sector 11 целиком.
  */
bool ResetCause_EraseLog(void);
//=============================================================================
/* === ДИАГНОСТИКА (временно, удалить после отладки) === */
/*
extern uint32_t Dbg_Slot;
extern uint32_t Dbg_Addr;
extern uint32_t Dbg_MagicWritten;
extern uint32_t Dbg_MagicReadBack;
extern uint32_t Dbg_MagicViaMemcpy;
extern uint32_t Dbg_FreeSlotAfter;
extern uint32_t Dbg_ReadLastIter1;   	// magic из слота 0 при повторном ReadLast
extern uint32_t Dbg_ReadLastIter2;  */ // magic из слота 1
//=============================================================================
#endif /* RESET_CAUSE_H */
