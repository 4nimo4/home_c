/*
 * power_modes.h
 *
 * Created on: 19 окт. 2026 г.
 * Author: mikhail
 *
 * Публичный интерфейс модуля управления режимами энергопотребления
 * STM32F407: SLEEP / STOP / STANDBY + измерение времени через RTC/DWT.
 */

#ifndef POWER_MODES_H
#define POWER_MODES_H

#include <stdint.h>

/*  Маркер STANDBY
 * Пишется в backup-регистр RTC_BKP_DR1 непосредственно перед входом
 * в STANDBY. После сброса MCU main() проверяет DR1: если там этот
 * маркер — значит произошёл warm boot после STANDBY (а не обычный
 * Power-On Reset), и нужно вызвать PWR_ReportStandbyWake().
 * */
#define STANDBY_MARKER 0x57ADB100UL

/*  Диагностические счётчики (определены в power_modes.c)
 * g_rtc_wakeup  — флаг "сработал RTC Wakeup Timer / Alarm" (ставится в IRQ)
 * g_cb_count    — счётчик вызовов HAL-колбэков RTC (для отладки дребезга)
 * g_cb_tick     — HAL_GetTick() на момент последнего колбэка
 * g_irq_*       — снимки регистров EXTI/RTC в момент прерывания пробуждения,
 *                 нужны только для диагностики "ложных" срабатываний IRQ.
 * */
extern volatile uint8_t  g_rtc_wakeup;
extern volatile uint32_t g_cb_count;
extern volatile uint32_t g_cb_tick;

extern volatile uint32_t g_irq_total;
extern volatile uint32_t g_irq_fake;
extern volatile uint32_t g_irq_exti_pr;
extern volatile uint32_t g_irq_rtc_isr;

/* ── Перечисление режимов питания (используется командным слоем UART/кнопки) */
typedef enum {
    PWR_MODE_NONE = 0,
    PWR_MODE_SLEEP,
    PWR_MODE_STOP,
    PWR_MODE_STANDBY
} PowerMode;

/* Прототип из main.c — нужен PWR_EnterStop() для восстановления тактирования
 * после выхода из STOP (HSE/PLL гасятся в STOP и требуют реконфигурации). */
void SystemClock_Config(void);

/* Инициализация модуля: включение тактирования PWR, backup-регулятора,
 * приоритетов и разрешение нужных IRQ (EXTI0, RTC_WKUP, RTC_Alarm). */
void PWR_Init(void);

/* Настройка/снятие RTC Wakeup Timer (WUT) — таймер автопробуждения,
 * используется режимами SLEEP и STOP (в STANDBY применяется Alarm A). */
void PWR_SetupWakeup(uint32_t seconds);
void PWR_DeactivateWakeup(void);

/* ── Команды режимов питания ───────────────────────────────────────────────
 * PWR_EnterSleep(seconds)
 *   Команда SLEEP: ядро Cortex-M останавливается (WFI), вся периферия
 *   и тактирование продолжают работать. Пробуждение — по RTC WUT или
 *   по кнопке/UART IRQ. Самый "лёгкий" режим, выход почти мгновенный.
 *
 * PWR_EnterStop(seconds)
 *   Команда STOP: останавливаются все тактовые генераторы (HSE/PLL),
 *   содержимое SRAM и регистров сохраняется. После пробуждения нужно
 *   заново настроить SystemClock_Config() и переинициализировать UART —
 *   это и есть основной вклад в T_exit у STOP.
 *
 * PWR_EnterStandby(seconds)
 *   Команда STANDBY: максимальная экономия энергии, содержимое SRAM
 *   теряется. Функция НЕ возвращается — выход из STANDBY эквивалентен
 *   аппаратному сбросу, выполнение продолжается с начала main().
 *   Время сна в этом случае не измерить напрямую (нет "живой" переменной),
 *   поэтому используется связка RTC backup-регистров + Alarm A
 *   (см. PWR_ReportStandbyWake).
 * ─────────────────────────────────────────────────────────────────────── */
void PWR_EnterSleep(uint32_t seconds);
void PWR_EnterStop(uint32_t seconds);
void PWR_EnterStandby(uint32_t seconds); /* не возвращается → Reset → main */

/* Формирует итоговый отчёт STANDBY WAKE после перезапуска MCU.
 * Вызывается из main() один раз, когда обнаружен STANDBY_MARKER в DR1. */
void PWR_ReportStandbyWake(void);

/* Снимок текущего времени RTC (через BYPSHAD) "до" операции и разница
 * "после" — основа для расчёта T_sleep в SLEEP/STOP. */
void PWR_RtcSnapshot(void);
int32_t PWR_RtcDiffMs(void);

/* Кто разбудил MCU в последний раз: 0 — сработал RTC (WUT/Alarm),
 * 1 — внешнее событие (кнопка и т.п.). Используется в RESULT-логе. */
uint8_t PWR_LastWakeSource(void);

#endif /* POWER_MODES_H */
