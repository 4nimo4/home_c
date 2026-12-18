/* power_modes.c  —  v12
 *
 * Управление энергопотреблением STM32F407:
 * SLEEP и STOP возвращаются в текущий контекст программы, а STANDBY
 * вызывает сброс МК. Для STANDBY параметры измерения сохраняются в
 * backup-регистрах RTC и читаются уже после нового старта программы.
 *
 * Важно: порядок операций, значения регистров и логика v12 сохранены.
 */

#include "power_modes.h"
#include "rtc.h"
#include "bkp_log.h"
#include "uart_log.h"
#include "main.h"
#include "usart.h"
#include <stdio.h>

/* ==========================================================================
 * DWT: измерение коротких интервалов в микросекундах
 * ========================================================================== */
/* Тактирование ядра после SystemClock_Config(): 168 МГц = 168 тактов/мкс. */
#define CPU_FREQ_MHZ     168UL

/* Включаем счётчик циклов DWT->CYCCNT. Он используется только для оценки
 * времени подготовки ко сну и времени восстановления после пробуждения. */
static inline void dwt_enable(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT       = 0U;
    DWT->CTRL        |= DWT_CTRL_CYCCNTENA_Msk;
}

/* Разность CYCCNT корректно считается и при переполнении uint32_t. */
static inline uint32_t dwt_us(uint32_t start, uint32_t stop)
{
    return (uint32_t)((stop - start) / CPU_FREQ_MHZ);
}

/* ==========================================================================
 * Глобальные признаки и диагностические счётчики
 * ========================================================================== */
/* Объявлены в power_modes.h, изменяются также из обработчиков прерываний. */
volatile uint8_t  g_rtc_wakeup  = 0U;
volatile uint32_t g_cb_tick     = 0U;
volatile uint32_t g_cb_count    = 0U;

volatile uint32_t g_irq_total   = 0U;
volatile uint32_t g_irq_fake    = 0U;
volatile uint32_t g_irq_exti_pr = 0U;
volatile uint32_t g_irq_rtc_isr = 0U;

/* ==========================================================================
 * Внутренний формат снимка RTC
 * ========================================================================== */
/* SSR — синхронный делитель, TR — BCD-время, prediv_s — значение PREDIV_S. */
typedef struct {
    uint32_t ssr;
    uint32_t tr;
    uint32_t prediv_s;
} RtcSnap_t;

/* Снимки непосредственно до WFI и сразу после выхода из SLEEP/STOP. */
static RtcSnap_t s_snap_before;
static RtcSnap_t s_snap_after;

/* По умолчанию пробуждение ожидается от RTC; 1 означает внешний источник. */
static uint8_t   g_wake_src = 0U;

/* Значение DR6, означающее: перед STANDBY RTC ещё не был инициализирован.
 * Ноль не используется как sentinel, потому что 00:00:00.000 — валидное время. */
#define BEFORE_MS_INVALID  0xFFFFFFFFUL

/* ==========================================================================
 * Преобразование времени RTC
 * ========================================================================== */
/* Поля часов, минут и секунд регистра RTC->TR хранятся в BCD. */
static inline uint32_t bcd2bin(uint32_t bcd)
{
    return ((bcd >> 4U) & 0xFU) * 10U + (bcd & 0xFU);
}

/* Переводим снимок в миллисекунды от начала суток.
 * В RTC SSR считает вниз: при SSR=PREDIV_S доля секунды равна 0. */
static uint32_t snap_to_ms(const RtcSnap_t *s)
{
    uint32_t sec    = bcd2bin( (s->tr >>  0U) & 0x7FU );
    uint32_t min    = bcd2bin( (s->tr >>  8U) & 0x7FU );
    uint32_t hr     = bcd2bin( (s->tr >> 16U) & 0x3FU );
    uint32_t sub_ms = (s->prediv_s - (s->ssr & 0x7FFFU)) * 1000U
                      / (s->prediv_s + 1U);
    return hr * 3600000U + min * 60000U + sec * 1000U + sub_ms;
}

/* Вывод decoded-значений и сырых регистров для проверки корректности снимка. */
static void snap_print(const char *tag, const RtcSnap_t *s)
{
    uint32_t sec    = bcd2bin( (s->tr >>  0U) & 0x7FU );
    uint32_t min    = bcd2bin( (s->tr >>  8U) & 0x7FU );
    uint32_t hr     = bcd2bin( (s->tr >> 16U) & 0x3FU );
    uint32_t sub_ms = (s->prediv_s - (s->ssr & 0x7FFFU)) * 1000U
                      / (s->prediv_s + 1U);
    UART_DiagFmt("%s time=%02lu:%02lu:%02lu.%03lu\r\n",
                 tag,
                 (unsigned long)hr,  (unsigned long)min,
                 (unsigned long)sec, (unsigned long)sub_ms);
    UART_DiagFmt("%s raw TR=0x%06lX SSR=0x%03lX ISR=0x%08lX\r\n",
                 tag,
                 (unsigned long)(s->tr  & 0x00FFFFFFuL),
                 (unsigned long)(s->ssr & 0x00000FFFuL),
                 (unsigned long) RTC->ISR);
}

/* ==========================================================================
 * Согласованное чтение RTC при BYPSHAD=1
 * ========================================================================== */
/* BYPSHAD отключает shadow-регистры: читаются непосредственно RTC-домены.
 * Пара SSR, TR, SSR принимается только если SSR не изменился во время чтения.
 * Это исключает снимок, разорванный границей секунды. */
static void rtc_read_bypshad(RtcSnap_t *out)
{
    uint32_t ssr1, tr, ssr2;
    uint32_t tries = 0U;

    out->prediv_s = RTC->PRER & 0x7FFFU;

    /* RTC защищён WPR: сначала unlock, затем включение BYPSHAD, затем lock. */
    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    SET_BIT(RTC->CR, RTC_CR_BYPSHAD);
    RTC->WPR = 0xFFU;
    __DSB();
    { volatile uint32_t d = 20U; while (d--) { __NOP(); } }

    do {
        ssr1 = RTC->SSR; tr = RTC->TR; ssr2 = RTC->SSR;
        tries++;
        if (ssr1 == ssr2) { out->ssr = ssr1; out->tr = tr; break; }
    } while (tries < 8U);

    /* Возвращаем стандартный режим shadow-регистров независимо от результата. */
    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    CLEAR_BIT(RTC->CR, RTC_CR_BYPSHAD);
    RTC->WPR = 0xFFU;
    __DSB();

    if (tries >= 8U) {
        out->ssr = ssr2; out->tr = tr;
        UART_DiagFmt("WARN: BYPSHAD %lu tries!\r\n", (unsigned long)tries);
    } else if (tries > 1U) {
        UART_DiagFmt("DBG: BYPSHAD ok after %lu tries\r\n", (unsigned long)tries);
    }
}

/* Быстрый вариант без UART: вызывается в измеряемых участках возле WFI. */
static void rtc_read_bypshad_fast(RtcSnap_t *out)
{
    uint32_t ssr1, tr, ssr2;
    uint32_t tries = 0U;

    out->prediv_s = RTC->PRER & 0x7FFFU;

    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    SET_BIT(RTC->CR, RTC_CR_BYPSHAD);
    RTC->WPR = 0xFFU;
    __DSB();
    { volatile uint32_t d = 20U; while (d--) { __NOP(); } }

    do {
        ssr1 = RTC->SSR; tr = RTC->TR; ssr2 = RTC->SSR;
        tries++;
        if (ssr1 == ssr2) { out->ssr = ssr1; out->tr = tr; break; }
    } while (tries < 8U);

    if (tries >= 8U) { out->ssr = ssr2; out->tr = tr; }

    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    CLEAR_BIT(RTC->CR, RTC_CR_BYPSHAD);
    RTC->WPR = 0xFFU;
    __DSB();
}

/* ==========================================================================
 * Проверка готовности RTC
 * ========================================================================== */
/* INITS устанавливается аппаратно после полной инициализации календаря RTC. */
static uint8_t rtc_wait_inits(uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    while (!(RTC->ISR & RTC_ISR_INITS))
    {
        if ((HAL_GetTick() - t0) >= timeout_ms) return 0U;
    }
    return 1U;
}

/* Возвращает текущие миллисекунды суток. Вызывается, когда RTC уже готов. */
static uint32_t rtc_now_ms(void)
{
    RtcSnap_t snap;
    rtc_read_bypshad_fast(&snap);
    return snap_to_ms(&snap);
}

/* ==========================================================================
 * Публичные функции снимков и расчёта дельты
 * ========================================================================== */
void PWR_RtcSnapshot(void)
{
    rtc_read_bypshad(&s_snap_before);
    snap_print("DBG before:", &s_snap_before);
    UART_DiagFmt("DBG before: PRER=0x%08lX A=%lu S=%lu\r\n",
                 (unsigned long) RTC->PRER,
                 (unsigned long)((RTC->PRER >> 16U) & 0x7FU),
                 (unsigned long) (RTC->PRER & 0x7FFFU));
}

static void PWR_RtcSnapshotAfterFast(void)
{
    rtc_read_bypshad_fast(&s_snap_after);
}

static void PWR_PrintSnapAfter(void)
{
    snap_print("DBG after: ", &s_snap_after);
}

/* Учитываем переход через 00:00:00, так как оба значения заданы в сутках. */
int32_t PWR_RtcDiffMs(void)
{
    uint32_t before_ms = snap_to_ms(&s_snap_before);
    uint32_t after_ms  = snap_to_ms(&s_snap_after);

    UART_DiagFmt("RTC diff: before_ms=%lu after_ms=%lu\r\n",
                 (unsigned long)before_ms,
                 (unsigned long)after_ms);

    if (after_ms >= before_ms)
        return (int32_t)(after_ms - before_ms);
    return (int32_t)(86400000UL - before_ms + after_ms);
}

/* ==========================================================================
 * Инициализация PWR и источников прерываний
 * ========================================================================== */
uint8_t PWR_LastWakeSource(void) { return g_wake_src; }

void PWR_Init(void)
{
    dwt_enable();
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWREx_EnableBkUpReg();

    /* EXTI0 — USER button; RTC_WKUP — SLEEP/STOP; Alarm — STANDBY. */
    HAL_NVIC_SetPriority(EXTI0_IRQn,     5, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
    HAL_NVIC_SetPriority(RTC_WKUP_IRQn,  0, 0);
    HAL_NVIC_EnableIRQ(RTC_WKUP_IRQn);
    HAL_NVIC_SetPriority(RTC_Alarm_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(RTC_Alarm_IRQn);
}

/* ==========================================================================
 * RTC Wake-up timer для SLEEP и STOP
 * ========================================================================== */
void PWR_SetupWakeup(uint32_t seconds)
{
    /* WUTR 16-битный; нулевое значение не допускаем. */
    if (seconds == 0U)    seconds = 1U;
    if (seconds > 65535U) seconds = 65535U;

    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();

    /* Сначала выключаем WUT. WUTR можно менять только при WUTWF=1. */
    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    CLEAR_BIT(RTC->CR, RTC_CR_WUTE | RTC_CR_WUTIE);

    {
        uint32_t timeout = 1000000U;
        while (!(RTC->ISR & RTC_ISR_WUTWF)) {
            if (--timeout == 0U) {
                RTC->WPR = 0xFFU;
                UART_SendString("[WUT] ERR: WUTWF timeout!\r\n");
                Error_Handler();
            }
        }
        UART_DiagFmt("[WUT] WUTWF=1, timeout_left=%lu\r\n", (unsigned long)timeout);
    }

    /* WUTF и EXTI/NVIC pending очищаются до нового запуска таймера. */
    do { CLEAR_BIT(RTC->ISR, RTC_ISR_WUTF); } while (RTC->ISR & RTC_ISR_WUTF);
    __DSB();
    RTC->WPR = 0xFFU;

    EXTI->IMR  &= ~EXTI_IMR_MR22;  EXTI->EMR  &= ~EXTI_EMR_MR22;
    EXTI->RTSR &= ~EXTI_RTSR_TR22; EXTI->FTSR &= ~EXTI_FTSR_TR22;
    EXTI->PR    =  EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    __DSB();

    g_rtc_wakeup  = 0U; g_cb_count    = 0U; g_cb_tick    = 0U;
    g_irq_total   = 0U; g_irq_fake    = 0U;
    g_irq_exti_pr = 0U; g_irq_rtc_isr = 0U;
    __DSB();

    /* WUCKSEL=100: CK_SPRE (1 Гц), поэтому WUTR=seconds-1. */
    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    MODIFY_REG(RTC->CR, RTC_CR_WUCKSEL_Msk, 0x00000004UL);
    RTC->WUTR = (seconds - 1U) & 0x0000FFFFUL;
    RTC->WPR  = 0xFFU;

    /* Линия EXTI22 доставляет событие Wake-up timer в NVIC. */
    EXTI->PR    =  EXTI_PR_PR22;
    EXTI->RTSR |=  EXTI_RTSR_TR22;
    EXTI->IMR  |=  EXTI_IMR_MR22;
    EXTI->PR    =  EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    __DSB();

    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    SET_BIT(RTC->CR, RTC_CR_WUTE | RTC_CR_WUTIE);
    RTC->WPR = 0xFFU;

    /* Не даём сразу возникшему служебному pending-флагу разбудить WFI. */
    { volatile uint32_t d = 2000U; while (d--) { __NOP(); } }
    EXTI->PR = EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    __DSB();

    UART_DiagFmt("[WUT] CR=0x%08lX | WUCKSEL=%lu | WUTE=%lu | WUTIE=%lu\r\n",
                 (unsigned long)RTC->CR,
                 (unsigned long)( RTC->CR        & 0x7UL),
                 (unsigned long)((RTC->CR >> 10U) & 0x1UL),
                 (unsigned long)((RTC->CR >> 14U) & 0x1UL));
    UART_DiagFmt("[WUT] WUTR=0x%04lX | ISR=0x%08lX | WUTF=%lu\r\n",
                 (unsigned long) RTC->WUTR,
                 (unsigned long) RTC->ISR,
                 (unsigned long)((RTC->ISR >> 10U) & 0x1UL));
    UART_DiagFmt("[WUT]    %lu s\r\n", (unsigned long)seconds);
    UART_DiagFmt("[WUT] g_rtc_wakeup=%u (must be 0!)\r\n", (unsigned int)g_rtc_wakeup);
}

void PWR_DeactivateWakeup(void)
{
    /* Отключаем источник, дожидаемся разрешения записи WUTR и сбрасываем WUTF. */
    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    CLEAR_BIT(RTC->CR, RTC_CR_WUTE | RTC_CR_WUTIE);
    { uint32_t t = 100000U; while (!(RTC->ISR & RTC_ISR_WUTWF)) { if (!--t) break; } }
    CLEAR_BIT(RTC->ISR, RTC_ISR_WUTF);
    RTC->WPR = 0xFFU;

    EXTI->IMR  &= ~EXTI_IMR_MR22;
    EXTI->RTSR &= ~EXTI_RTSR_TR22;
    EXTI->PR    =  EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    UART_DiagString("[WUT] WUT disarmed.\r\n");
}

/* ==========================================================================
 * SLEEP: ядро останавливается, тактирование и контекст сохраняются
 * ========================================================================== */
void PWR_EnterSleep(uint32_t seconds)
{
    uint32_t dwt_t0, dwt_t1, dwt_t2, dwt_t3;
    uint32_t t_enter_us, t_exit_us;
    int32_t  t_sleep_ms;
    uint32_t was_rxneie;   /* Исходное состояние UART RX interrupt. */

    HAL_GPIO_WritePin(GPIOD, LD4_Pin, GPIO_PIN_RESET);
    UART_SendString("STATUS SLEEP\r\n");

    g_wake_src = 1U;
    PWR_SetupWakeup(seconds);

    PWR_RtcSnapshot();
    UART_DiagFmt("WUT armed for %lu s\r\n", (unsigned long)seconds);
    while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) == RESET) {}

    /* UART RX и EXTI кнопки не должны немедленно разбудить WFI. */
    was_rxneie = (huart2.Instance->CR1 & USART_CR1_RXNEIE) ? 1U : 0U;
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_RXNE);
    __HAL_UART_DISABLE_IT(&huart2, UART_IT_TXE);
    EXTI->IMR &= ~(EXTI_IMR_MR0 | EXTI_IMR_MR1);
    EXTI->EMR &= ~(EXTI_EMR_MR0 | EXTI_EMR_MR1);
    EXTI->PR   =  0xFFFFFFFFUL;
    NVIC_ClearPendingIRQ(EXTI0_IRQn);
    NVIC_ClearPendingIRQ(EXTI1_IRQn);
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);

    /* SysTick отключается, иначе его периодическое прерывание разбудит ядро. */
    HAL_SuspendTick();
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
    SCB->ICSR      =  SCB_ICSR_PENDSTCLR_Msk;

    EXTI->PR = 0xFFFFFFFFUL;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    NVIC_ClearPendingIRQ(EXTI0_IRQn);
    __DSB(); __ISB();

    /* T_enter: только быстрый снимок RTC перед фактическим WFI. */
    dwt_t0 = DWT->CYCCNT;
    rtc_read_bypshad_fast(&s_snap_before);
    dwt_t1     = DWT->CYCCNT;
    t_enter_us = dwt_us(dwt_t0, dwt_t1);

    HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI);

    /* Исполнение продолжается здесь после разрешённого прерывания RTC. */
    dwt_t2 = DWT->CYCCNT;
    PWR_RtcSnapshotAfterFast();

    SysTick->VAL   = 0UL;
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
    HAL_ResumeTick();

    dwt_t3    = DWT->CYCCNT;
    t_exit_us = dwt_us(dwt_t2, dwt_t3);

    if (was_rxneie)
        __HAL_UART_ENABLE_IT(&huart2, UART_IT_RXNE);

    EXTI->PR   =  0xFFFFFFFFUL;
    EXTI->IMR |=  EXTI_IMR_MR0;
    NVIC_ClearPendingIRQ(EXTI0_IRQn);
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);

    t_sleep_ms = PWR_RtcDiffMs();

    UART_DiagFmt("[WAKE] g_irq_total=%lu g_irq_fake=%lu\r\n",
                 (unsigned long)g_irq_total, (unsigned long)g_irq_fake);
    UART_DiagFmt("[WAKE] snap EXTI_PR=0x%08lX\r\n",  (unsigned long)g_irq_exti_pr);
    UART_DiagFmt("[WAKE] snap RTC_ISR=0x%08lX WUTF=%lu\r\n",
                 (unsigned long)g_irq_rtc_isr,
                 (unsigned long)((g_irq_rtc_isr >> 10U) & 1UL));
    UART_DiagFmt("[WAKE] g_rtc_wakeup=%u g_cb_count=%lu\r\n",
                 (unsigned int)g_rtc_wakeup, (unsigned long)g_cb_count);
    PWR_PrintSnapAfter();

    if (!g_rtc_wakeup)
        UART_SendString("[SLEEP] WARN: WUT не сработал!\r\n");
    else
        g_wake_src = 0U;

    PWR_DeactivateWakeup();
    EXTI->PR = EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    g_rtc_wakeup = 0U;
    g_cb_tick    = 0U;

    UART_SendString("STATUS RUN\r\n");
    UART_SendString("========== SLEEP REPORT ==========\r\n");
    UART_SendFmt("  T_enter : %lu us  (RTC snap before WFI)\r\n",        (unsigned long)t_enter_us);
    UART_SendFmt("  T_sleep : %ld ms  (RTC BYPSHAD delta)\r\n",          (long)t_sleep_ms);
    UART_SendFmt("  T_exit  : %lu us  (RTC snap + SysTick restore)\r\n", (unsigned long)t_exit_us);
    UART_SendString("==================================\r\n");
    UART_SendFmt("RESULT SLEEP enter_us=%lu sleep_ms=%ld exit_us=%lu cbcount=%lu src=%s\r\n",
                 (unsigned long)t_enter_us,
                 (long)t_sleep_ms,
                 (unsigned long)t_exit_us,
                 (unsigned long)g_cb_count,
                 g_wake_src ? "BTN" : "RTC");
}

/* ==========================================================================
 * STOP: ядро и большинство тактов остановлены; после WFI нужен PLL restore
 * ========================================================================== */
void PWR_EnterStop(uint32_t seconds)
{
    uint32_t dwt_t0, dwt_t1, dwt_t2, dwt_t3;
    uint32_t t_enter_us, t_exit_us;
    int32_t  t_sleep_ms;

    HAL_GPIO_WritePin(GPIOD, LD4_Pin, GPIO_PIN_RESET);
    UART_SendString("STATUS STOP\r\n");

    g_wake_src = 1U;
    PWR_SetupWakeup(seconds);

    PWR_RtcSnapshot();
    UART_DiagFmt("WUT armed for %lu s\r\n", (unsigned long)seconds);
    while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) == RESET) {}

    HAL_SuspendTick();
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
    SCB->ICSR      =  SCB_ICSR_PENDSTCLR_Msk;
    __DSB(); __ISB();

    dwt_t0 = DWT->CYCCNT;
    rtc_read_bypshad_fast(&s_snap_before);
    dwt_t1     = DWT->CYCCNT;
    t_enter_us = dwt_us(dwt_t0, dwt_t1);

    HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);

    dwt_t2 = DWT->CYCCNT;
    PWR_RtcSnapshotAfterFast();

    /* STOP переключает системное тактирование: восстанавливаем PLL и UART. */
    SystemClock_Config();
    SysTick->VAL   = 0UL;
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
    HAL_ResumeTick();
    MX_USART2_UART_Init();

    dwt_t3    = DWT->CYCCNT;
    t_exit_us = dwt_us(dwt_t2, dwt_t3);

    t_sleep_ms = PWR_RtcDiffMs();
    PWR_PrintSnapAfter();

    if (g_rtc_wakeup) { g_wake_src = 0U; PWR_DeactivateWakeup(); }
    EXTI->PR = EXTI_PR_PR0 | EXTI_PR_PR22;
    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    g_rtc_wakeup = 0U;
    g_cb_tick    = 0U;

    UART_SendString("STATUS RUN\r\n");
    UART_SendString("========== STOP REPORT ==========\r\n");
    UART_SendFmt("  T_enter : %lu us  (RTC snap before WFI)\r\n",         (unsigned long)t_enter_us);
    UART_SendFmt("  T_sleep : %ld ms  (RTC BYPSHAD delta)\r\n",           (long)t_sleep_ms);
    UART_SendFmt("  T_exit  : %lu us  (RTC snap + PLL + UART init)\r\n",  (unsigned long)t_exit_us);
    UART_SendString("=================================\r\n");
    UART_SendFmt("RESULT STOP enter_us=%lu sleep_ms=%ld exit_us=%lu cbcount=%lu src=%s\r\n",
                 (unsigned long)t_enter_us,
                 (long)t_sleep_ms,
                 (unsigned long)t_exit_us,
                 (unsigned long)g_cb_count,
                 g_wake_src ? "BTN" : "RTC");
}

/* ==========================================================================
 * STANDBY: RTC Alarm A будит МК через полный reset
 * ========================================================================== */
void PWR_EnterStandby(uint32_t seconds)
{
    uint32_t dwt_t0, dwt_t1;
    uint32_t t_enter_us;

    dwt_t0 = DWT->CYCCNT;
    UART_DiagFmt("[STANDBY] Вход на %lu с...\r\n", (unsigned long)seconds);

    /* DR6 содержит момент входа. При неготовом RTC оставляем явный sentinel. */
    uint32_t before_ms = BEFORE_MS_INVALID;

    UART_DiagFmt("[STANDBY] ISR=0x%08lX INITS=%lu RSF=%lu\r\n",
                 (unsigned long)RTC->ISR,
                 (unsigned long)((RTC->ISR & RTC_ISR_INITS) ? 1U : 0U),
                 (unsigned long)((RTC->ISR & RTC_ISR_RSF)   ? 1U : 0U));

    if (rtc_wait_inits(2500U))
    {
        /* RSF гарантирует синхронизацию shadow-регистров после запуска RTC. */
        HAL_RTC_WaitForSynchro(&hrtc);

        RtcSnap_t now;
        rtc_read_bypshad(&now);
        before_ms = snap_to_ms(&now);

        UART_DiagFmt("[STANDBY] INITS=1 OK, before_ms=%lu\r\n",
                     (unsigned long)before_ms);
        snap_print("[STANDBY] snap:", &now);
    }
    else
    {
        /* После wake T_sleep будет принят равным заданной длительности Alarm A. */
        UART_DiagString("[STANDBY] INITS таймаут: before_ms=INVALID\r\n");
    }

    /* Backup domain питается от VBAT/backup-регулятора и переживает reset. */
    HAL_PWR_EnableBkUpAccess();
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR6, before_ms);
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR9, seconds);

    /* Исключаем старый WUT и все pending-флаги как ложные источники пробуждения. */
    PWR_DeactivateWakeup();

    __HAL_RCC_PWR_CLK_ENABLE();
    SET_BIT(PWR->CR, PWR_CR_CWUF | PWR_CR_CSBF);
    __DSB();

    EXTI->PR = 0xFFFFFFFFUL;
    __DSB();

    RTC->WPR = 0xCAU; RTC->WPR = 0x53U;
    CLEAR_BIT(RTC->ISR, RTC_ISR_WUTF | RTC_ISR_ALRAF);
    RTC->WPR = 0xFFU;
    __DSB();

    NVIC_ClearPendingIRQ(RTC_WKUP_IRQn);
    NVIC_ClearPendingIRQ(RTC_Alarm_IRQn);
    NVIC_ClearPendingIRQ(EXTI0_IRQn);
    __DSB();

    { volatile uint32_t d = 20000U; while (d--) { __NOP(); } }

    EXTI->PR = 0xFFFFFFFFUL;
    SET_BIT(PWR->CR, PWR_CR_CWUF);
    __DSB();

    /* Alarm A сравнивает время суток. Маска даты допускает переход через полночь. */
    HAL_RTC_DeactivateAlarm(&hrtc, RTC_ALARM_A);

    RTC_TimeTypeDef t; RTC_DateTypeDef d;
    HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);
    (void)d;

    uint32_t total_sec = (t.Hours * 3600U + t.Minutes * 60U + t.Seconds + seconds)
                         % 86400U;

    RTC_AlarmTypeDef alarm = {0};
    alarm.AlarmTime.Hours          = total_sec / 3600U;
    alarm.AlarmTime.Minutes        = (total_sec % 3600U) / 60U;
    alarm.AlarmTime.Seconds        = total_sec % 60U;
    alarm.AlarmTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    alarm.AlarmTime.StoreOperation = RTC_STOREOPERATION_RESET;
    alarm.AlarmMask                = RTC_ALARMMASK_DATEWEEKDAY;
    alarm.AlarmSubSecondMask       = RTC_ALARMSUBSECONDMASK_ALL;
    alarm.AlarmDateWeekDaySel      = RTC_ALARMDATEWEEKDAYSEL_DATE;
    alarm.AlarmDateWeekDay         = 1U;
    alarm.Alarm                    = RTC_ALARM_A;

    if (HAL_RTC_SetAlarm_IT(&hrtc, &alarm, RTC_FORMAT_BIN) != HAL_OK)
        Error_Handler();

    UART_DiagFmt("[STANDBY] Alarm A -> %02lu:%02lu:%02lu\r\n",
                 (unsigned long)alarm.AlarmTime.Hours,
                 (unsigned long)alarm.AlarmTime.Minutes,
                 (unsigned long)alarm.AlarmTime.Seconds);

    /* Alarm A подключён к EXTI17; event и interrupt разрешены для wake-up. */
    EXTI->IMR  |=  EXTI_IMR_MR17;
    EXTI->RTSR |=  EXTI_RTSR_TR17;
    EXTI->EMR  |=  EXTI_EMR_MR17;
    EXTI->PR    =  EXTI_PR_PR17;
    NVIC_ClearPendingIRQ(RTC_Alarm_IRQn);
    __DSB();

    dwt_t1     = DWT->CYCCNT;
    t_enter_us = dwt_us(dwt_t0, dwt_t1);

    UART_SendString("STATUS STANDBY\r\n");
    UART_SendString("========== STANDBY REPORT (partial) ==========\r\n");
    UART_SendFmt("  T_enter : %lu us  (перед STANDBY)\r\n", (unsigned long)t_enter_us);
    UART_DiagFmt("  before_ms: %lu\r\n", (unsigned long)before_ms);
    UART_SendString("  T_sleep : (см. RESULT STANDBY после сброса)\r\n");
    UART_SendString("  T_exit  : N/A (холодный старт)\r\n");
    UART_SendString("==============================================\r\n");

    while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) == RESET) {}

    HAL_GPIO_WritePin(GPIOD, LD4_Pin, GPIO_PIN_RESET);
    HAL_PWREx_EnableBkUpReg();

    /* DR1 записывается последним: только полностью настроенный вход считается
     * STANDBY-сеансом, который main() должен обработать как warm-boot. */
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, STANDBY_MARKER);

    SET_BIT(PWR->CR, PWR_CR_CWUF);
    __DSB();
    { volatile uint32_t d2 = 500U; while (d2--) { __NOP(); } }

    /* После этой команды код не продолжается: Alarm A вызовет reset. */
    HAL_PWR_EnterSTANDBYMode();
}

/* ==========================================================================
 * Отчёт после пробуждения из STANDBY
 * ========================================================================== */
void PWR_ReportStandbyWake(void)
{
    /* Эти значения записаны перед STANDBY и пережили reset в backup domain. */
    uint32_t before_ms = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR6);
    uint32_t seconds   = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9);

    UART_DiagFmt("[STANDBY WAKE] before_ms=0x%08lX  seconds=%lu\r\n",
                 (unsigned long)before_ms,
                 (unsigned long)seconds);

    /* Не позволяем повреждённому DR9 сформировать бессмысленный отчёт. */
    if (seconds == 0U || seconds > 86400U) {
        UART_DiagString("[STANDBY WAKE] WARN: seconds некорректен, используем 10\r\n");
        seconds = 10U;
    }

    int32_t    t_sleep_ms;
    const char *src;

    if (before_ms == BEFORE_MS_INVALID)
    {
        /* До STANDBY RTC не был готов, поэтому реальную дельту прочитать нельзя. */
        t_sleep_ms = (int32_t)(seconds * 1000UL);
        src = "Alarm_A";
        UART_DiagString("[STANDBY WAKE] before=INVALID (INITS=0 при входе), "
                        "T_sleep=seconds*1000\r\n");
    }
    else if (before_ms >= 86400000UL)
    {
        /* DR6 должен содержать только миллисекунды суток или sentinel. */
        t_sleep_ms = (int32_t)(seconds * 1000UL);
        src = "Alarm_A_fallback";
        UART_DiagFmt("[STANDBY WAKE] WARN: before_ms=%lu некорректен\r\n",
                     (unsigned long)before_ms);
    }
    else
    {
        /* Нормальный путь: сравниваем сохранённый снимок с текущим RTC. */
        if (rtc_wait_inits(2500U)) {
            HAL_RTC_WaitForSynchro(&hrtc);
        } else {
            UART_DiagString("[STANDBY WAKE] WARN: INITS таймаут при чтении after_ms\r\n");
        }

        uint32_t after_ms = rtc_now_ms();

        uint32_t delta;
        if (after_ms >= before_ms)
            delta = after_ms - before_ms;
        else
            delta = 86400000UL - before_ms + after_ms;

        /* Запас 5 с покрывает reset, инициализацию и печать до чтения RTC. */
        uint32_t expected_ms = seconds * 1000UL;
        if (delta > expected_ms + 5000UL) {
            UART_DiagFmt("[STANDBY WAKE] WARN: delta=%lu нереальна, fallback\r\n",
                         (unsigned long)delta);
            t_sleep_ms = (int32_t)expected_ms;
            src = "Alarm_A_fallback";
        } else {
            t_sleep_ms = (int32_t)delta;
            src = "RTC_delta";
            UART_DiagFmt("[STANDBY WAKE] before=%lu after=%lu delta=%ld ms\r\n",
                         (unsigned long)before_ms,
                         (unsigned long)after_ms,
                         (long)t_sleep_ms);
        }
    }

    /* Следующий запуск без нового STANDBY должен считаться cold boot. */
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, 0x0000BEEFUL);

    UART_SendString("========== STANDBY REPORT (wake) ==========\r\n");
    UART_SendString("  T_enter : (см. предыдущий лог)\r\n");
    UART_SendFmt(  "  T_sleep : %ld ms  (Alarm A, %lu s)\r\n",
                   (long)t_sleep_ms, (unsigned long)seconds);
    UART_SendString("  T_exit  : N/A (холодный старт)\r\n");
    UART_SendString("==========================================\r\n");
    UART_SendFmt("RESULT STANDBY sleep_ms=%ld src=%s\r\n",
                 (long)t_sleep_ms, src);
}

/* ==========================================================================
 * HAL callbacks RTC
 * ========================================================================== */
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc_h)
{
    (void)hrtc_h;
    /* WUT используется только для SLEEP/STOP. Флаг устанавливается в IRQ
     * обработчике stm32f4xx_it.c, где можно зафиксировать первичные флаги. */
}

void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *hrtc_h)
{
    (void)hrtc_h;
    /* При STANDBY callback практически не нужен после reset, но оставлен
     * корректным и для случаев, когда Alarm A сработает в обычном режиме. */
    g_cb_tick    = HAL_GetTick();
    g_cb_count++;
    g_rtc_wakeup = 1U;
}
