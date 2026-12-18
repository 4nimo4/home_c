/*
 * pwm_adc.c
 *
 *  Created on: Jun 23, 2026
 *      Author: mikhail
 */

/* pwm_adc.c
 * Реализация управления PWM + энкодер + ADC.
 */

#include "pwm_adc.h"
#include "tim.h"
#include "adc.h"
#include "usart.h"
#include <string.h>
#include <stdio.h>

/* Внешние дескрипторы периферии (созданы CubeMX) ---------------------------*/
extern TIM_HandleTypeDef htim10;
extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim5;
extern ADC_HandleTypeDef hadc1;
extern UART_HandleTypeDef huart2;

/* Внутренние переменные -----------------------------------------------------*/
static int8_t   s_level    = 0;
static int16_t  s_duty     = 0;
static uint16_t s_last_enc = 0;
static int32_t  s_enc_acc  = 0;

/* ---------------------------------------------------------------------------*/

void pwm_adc_init(void)
{
    /* 1) TIM5 — микросекундный счётчик
     *    APB1 = 42 МГц, TIM5 на шине APB1×2 = 84 МГц
     *    Prescaler = 83 → 1 тик = 1 мкс, ARR = 0xFFFFFFFF
     */
    HAL_TIM_Base_Start(&htim5);

    /* 2) TIM10_CH1 — PWM на PB8 (светодиод через RC) */
    HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1);
    __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, 0);

    /* 3) TIM3 — энкодер */
    HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL);
    __HAL_TIM_SET_COUNTER(&htim3, 0);
    s_last_enc = 0;
}

/* ---------------------------------------------------------------------------*/

uint16_t pwm_adc_read_raw(void)
{
    uint16_t val = 0;
    HAL_ADC_Start(&hadc1);
    if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK)
        val = (uint16_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return val;
}

/* ---------------------------------------------------------------------------*/

uint32_t pwm_adc_read_mv(uint8_t n_avg)
{
    uint32_t sum = 0;
    if (n_avg == 0) n_avg = 1;
    for (uint8_t i = 0; i < n_avg; i++)
        sum += pwm_adc_read_raw();
    return (sum / n_avg) * VDD_MV / 4095u;
}

/* ---------------------------------------------------------------------------*/

int16_t pwm_adc_get_duty(void)
{
    return s_duty;
}

/* ---------------------------------------------------------------------------*/

void pwm_adc_update(void)
{
    /* --- 1. Читаем энкодер ------------------------------------------------*/
    int32_t cur_enc = (int32_t)__HAL_TIM_GET_COUNTER(&htim3);
    int32_t delta   = cur_enc - (int32_t)s_last_enc;

    /* обработка переполнения счётчика TIM3 */
    if (delta >  (ENC_ARR / 2)) delta -= (ENC_ARR + 1);
    if (delta < -(ENC_ARR / 2)) delta += (ENC_ARR + 1);

    s_last_enc  = (uint16_t)cur_enc;
    s_enc_acc  += delta;

    /* --- 2. Тики → уровень ------------------------------------------------*/
    int8_t changed = 0;

    while (s_enc_acc >= ENC_STEP_TICKS)
    {
        if (s_level < LEVEL_MAX) { s_level++; changed = 1; }
        s_enc_acc -= ENC_STEP_TICKS;
    }
    while (s_enc_acc <= -ENC_STEP_TICKS)
    {
        if (s_level > 0) { s_level--; changed = 1; }
        s_enc_acc += ENC_STEP_TICKS;
    }

    /* --- 3. Обновляем PWM и UART ------------------------------------------*/
    if (changed)
    {
        float x = (float)s_level / (float)LEVEL_MAX;
        s_duty  = (int16_t)(PWM_ARR * x);
        __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, (uint32_t)s_duty);

        uint32_t mv = pwm_adc_read_mv(8);
        uint32_t v_int  = mv / 1000u;
        uint32_t v_frac = mv % 1000u;

        char buf[64];
        int  n = snprintf(buf, sizeof(buf),
                          "level=%d duty=%d V=%lu.%03lu\r\n",
                          (int)s_level, (int)s_duty,
                          (unsigned long)v_int,
                          (unsigned long)v_frac);
        if (n > 0)
            HAL_UART_Transmit(&huart2, (uint8_t*)buf, (uint16_t)n, 100);
    }

    HAL_Delay(1);
}

