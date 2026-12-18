/*
 * blink.c
 *  Обновляет LED платы STM32F4Discovery.
       PD12 — Green 	Led
       PD13 — Orange 	Led
       PD14 — Red 		Led
       PD15 — Blue 		Led

   Неблокирующий автомат мигания для STM32F4Discovery.
   PD12 — Green (горит постоянно)
   PD13 — Orange, PD14 — Red, PD15 — Blue (мигают по кругу)

 */
/* blink.c

*/
#include "blink.h"

/* --- Состояние автомата  --- */
static BlinkPhase_t phase       = PHASE_ORANGE;
static uint32_t     phase_start = 0;
static uint8_t      initialized = 0;

void blink(void)
{
    uint32_t now     = HAL_GetTick();
    uint32_t elapsed;

    /* Первый вызов — инициализируем отсчёт */
    if (!initialized)
    {
        phase_start = now;
        initialized = 1;
    }

    elapsed = now - phase_start;

    switch (phase)
    {
        case PHASE_ORANGE:
            if (elapsed < T_ON) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13, GPIO_PIN_SET);
            } else if (elapsed < T_ON + T_GAP) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13, GPIO_PIN_RESET);
            } else {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13, GPIO_PIN_RESET);
                phase = PHASE_RED;
                phase_start = now;
            }
            break;

        case PHASE_RED:
            if (elapsed < T_ON) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14, GPIO_PIN_SET);
            } else if (elapsed < T_ON + T_GAP) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14, GPIO_PIN_RESET);
            } else {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14, GPIO_PIN_RESET);
                phase = PHASE_BLUE;
                phase_start = now;
            }
            break;

        case PHASE_BLUE:
            if (elapsed < T_ON) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_15, GPIO_PIN_SET);
            } else if (elapsed < T_ON + T_GAP) {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_15, GPIO_PIN_RESET);
            } else {
                HAL_GPIO_WritePin(GPIOD, GPIO_PIN_15, GPIO_PIN_RESET);
                phase = PHASE_GREEN;
                phase_start = now;
            }
            break;

        case PHASE_GREEN:
                    if (elapsed < T_ON) {
                        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, GPIO_PIN_SET);
                    } else if (elapsed < T_ON + T_GAP) {
                        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, GPIO_PIN_RESET);
                    } else {
                        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, GPIO_PIN_RESET);
                        phase = PHASE_PAUSE;
                        phase_start = now;
                    }
                    break;

        case PHASE_PAUSE:
            if (elapsed >= T_PAUSE) {
                phase = PHASE_ORANGE;
                phase_start = now;
            }
            break;

        default:
            phase = PHASE_ORANGE;
            phase_start = now;
            break;
    }
}
