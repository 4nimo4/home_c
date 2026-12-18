/*
 * led_pattern.c
 *  Индикация событий LED-ами PD12..PD15. Без блокировок, на HAL_GetTick().
 */
#include "led_pattern.h"

typedef enum {
    LP_IDLE = 0,     /* ничего не показываем                             */
    LP_SAVE,         /* 3 мигания после успешной/пропущенной записи      */
    LP_ERASE_HOLD,   /* медленное мигание во время удержания             */
    LP_ERASE_DONE,   /* быстрая серия после успешного стирания           */
    LP_ERROR         /* быстрая серия-ошибка (запись или стирание)       */
} LedPatternState_t;

static LedPatternState_t lp_state    = LP_IDLE;
static uint32_t          lp_tick     = 0;
static uint8_t           lp_blink    = 0;
static uint8_t           lp_phase_on = 1;

/* ============================================================================
 *  ХЕЛПЕР: управление всеми четырьмя светодиодами
 *    PD12 — Green, PD13 — Orange, PD14 — Red, PD15 — Blue
 * ==========================================================================*/
void led_all(uint8_t on)
{
    GPIO_PinState s = on ? GPIO_PIN_SET : GPIO_PIN_RESET;

    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, s);   /* Green  */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13, s);   /* Orange */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14, s);   /* Red    */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_15, s);   /* Blue   */
}

/* Общий запуск любого мигающего паттерна. */
static void start_pattern(LedPatternState_t st)
{
    lp_blink    = 0;
    lp_phase_on = 1;
    lp_tick     = HAL_GetTick();
    led_all(1);
    lp_state    = st;
}

/* ============================================================================
 *  ЗАПУСК ПАТТЕРНОВ (с учётом результата операции)
 * ==========================================================================*/
void led_pattern_start_save(FsResult_t res)
{
    /* Успех ИЛИ «данные не изменились» — одинаково 3 ровных мигания.
     * Ошибка записи — отдельный «аварийный» паттерн. */
    if (res == FS_ERR_ERASE || res == FS_ERR_PROGRAM || res == FS_ERR_NO_SPACE)
        start_pattern(LP_ERROR);
    else
        start_pattern(LP_SAVE);
}

void led_pattern_start_erase(FsResult_t res)
{
    if (res == FS_OK)
        start_pattern(LP_ERASE_DONE);
    else
        start_pattern(LP_ERROR);
}

/* ============================================================================
 *  ПРОКРУТКА ИНДИКАЦИИ (вызывается из while(1))
 * ==========================================================================*/
void led_pattern_update(void)
{
    uint32_t now = HAL_GetTick();
    uint32_t el  = now - lp_tick;

    switch (lp_state)
    {
    case LP_SAVE:                        /* 3 медленных мигания */
        if (lp_phase_on)
        {
            if (el >= IND_ON_MS) { led_all(0); lp_phase_on = 0; lp_tick = now; }
        }
        else
        {
            if (el >= IND_OFF_MS)
            {
                lp_blink++;
                lp_phase_on = 1;
                lp_tick     = now;
                if (lp_blink >= IND_BLINK_COUNT) { led_all(0); lp_state = LP_IDLE; }
                else                             { led_all(1); }
            }
        }
        break;

    case LP_ERASE_DONE:                  /* быстрая серия успеха */
        if (lp_phase_on)
        {
            if (el >= ERASE_DONE_ON_MS) { led_all(0); lp_phase_on = 0; lp_tick = now; }
        }
        else
        {
            if (el >= ERASE_DONE_OFF_MS)
            {
                lp_blink++;
                lp_phase_on = 1;
                lp_tick     = now;
                if (lp_blink >= ERASE_DONE_COUNT) { led_all(0); lp_state = LP_IDLE; }
                else                              { led_all(1); }
            }
        }
        break;

    case LP_ERROR:                       /* быстрая серия-ошибка */
        if (lp_phase_on)
        {
            if (el >= ERR_ON_MS) { led_all(0); lp_phase_on = 0; lp_tick = now; }
        }
        else
        {
            if (el >= ERR_OFF_MS)
            {
                lp_blink++;
                lp_phase_on = 1;
                lp_tick     = now;
                if (lp_blink >= ERR_BLINK_COUNT) { led_all(0); lp_state = LP_IDLE; }
                else                             { led_all(1); }
            }
        }
        break;

    default:
        break;
    }
}

/* «Медленное» мигание во время удержания кнопки. */
void led_pattern_hold_tick(void)
{
    uint32_t now = HAL_GetTick();
    uint32_t el  = now - lp_tick;

    if (lp_state != LP_ERASE_HOLD)      /* первый вход в режим удержания */
    {
        lp_state    = LP_ERASE_HOLD;
        lp_phase_on = 1;
        lp_tick     = now;
        led_all(1);
        return;
    }

    if (lp_phase_on)
    {
        if (el >= ERASE_BLINK_ON_MS)
        { led_all(0);
        lp_phase_on = 0;
        lp_tick = now;
        }
    }
    else
    {
        if (el >= ERASE_BLINK_OFF_MS)
        { led_all(1); lp_phase_on = 1;
        lp_tick = now;
        }
    }
}

/* Активна ли индикация? Пока 1 — blink() НЕ должен трогать LED. */
uint8_t led_pattern_is_active(void)
{
    return (lp_state != LP_IDLE) ? 1 : 0;
}

/* ============================================================================
 * HEARTBEAT зелёного LED (PD12) — «программа жива».
 * Вызывать из while(1). НЕ работает, пока идёт паттерн (см. main.c).
 * ==========================================================================*/
void led_heartbeat_tick(void)
{
    static uint32_t hb_tick = 0;
    static uint8_t  hb_on   = 0;
    const uint32_t HALF = 500U;   /* 0.5 c горит / 0.5 c гаснет */

    uint32_t now = HAL_GetTick();
    if ((now - hb_tick) >= HALF)
    {
        hb_tick = now;
        hb_on   = !hb_on;
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12,   /* Green */
                          hb_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
}

