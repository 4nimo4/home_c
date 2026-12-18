/*
 * reset_cause.h
 * ============================================================================
 *  Определение ПРИЧИНЫ перезагрузки MCU по регистру RCC_CSR и сохранение
 *  результата в Sector 11 (0x080E0000, «11-я область»).
 *
 *  ПОРЯДОК ВЫЗОВА (см. main.c):
 *      SystemClock_Config();
 *      ResetCause_Detect();        // СРАЗУ — читаем/чистим RCC_CSR
 *      ... MX_GPIO_Init(), MX_RTC_Init() ...
 *      ResetCause_SaveToFlash();   // ПОСЛЕ RTC — нужно время
 *      ResetCause_ShowLed();       // Red (кнопка) / Orange (watchdog)
 *
 *  ИНДИКАЦИЯ (свободные LED):
 *      Красный  (PD14, LD5) — сброс от кнопки Reset (RCC_CSR.PINRST);
 *      Оранжевый(PD13, LD3) — сброс от Watchdog (IWDGRST / WWDGRST).
 *      Зелёный (PD12) и Синий (PD15) — резерв под Задачу 2.
 * ============================================================================
 */

#ifndef INC_RESET_CAUSE_H_
#define INC_RESET_CAUSE_H_

#include "main.h"
#include <stdint.h>

/* --- Биты маски причин (наша раскладка, НЕ равно RCC_CSR) --- */
#define RC_PIN     (1u << 0)   /* PINRST   — кнопка Reset (NRST)          */
#define RC_POR     (1u << 1)   /* PORRST   — power-on / brown-out         */
#define RC_SFT     (1u << 2)   /* SFTRST   — программный сброс            */
#define RC_IWDG    (1u << 3)   /* IWDGRST  — независимый watchdog (IWDG)  */
#define RC_WWDG    (1u << 4)   /* WWDGRST  — оконный watchdog (WWDG)      */
#define RC_LPWR    (1u << 5)   /* LPWRRST  — low-power reset              */
#define RC_OBL     (1u << 6)   /* OBLRST   — option-byte loader reset     */
#define RC_BOR 	   (1u << 7)   /* BORRSTF — brown-out reset (просадка питания) */

/* Прочитать RCC_CSR, собрать маску, ОЧИСТИТЬ флаги.
 * Вызывать ОДИН РАЗ сразу после SystemClock_Config(). */
void     ResetCause_Detect(void);

/* Маска RC_* «что сработало» (для отладки/логики). */
uint16_t ResetCause_GetFlags(void);

/* Красный (PINRST) / Оранжевый (IWDG/WWDG) — постоянное горение. */
void     ResetCause_ShowLed(void);

/* Записать ResetRecord_t в Sector 11 (время из RTC). Вызывать ПОСЛЕ MX_RTC_Init(). */
void     ResetCause_SaveToFlash(void);

/* Заполнить строку-причину текстом ("NR", "WDT", "NR+WDT", "POR"…).
 * out — буфер минимум REASON_TEXT_LEN, cap — его размер. */
void ResetCause_FillText(uint16_t flags, char *out, uint32_t cap);

#endif /* INC_RESET_CAUSE_H_ */

