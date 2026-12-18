/*
 *  my_light.c
 *
 *  Created on: Jun 15, 2026
 *      Author: mikhail
 *
 * Простой автомат освещения с гистерезисом.
 *
 * Аппаратная привязка:
 *  - LDR  на PA1 (ADC1_IN1),
 *  - POT  на PA3 (ADC1_IN3),
 *  - LED  на LD4 (PD12).
 *
 * Логика:
 *  - периодически опрашивает два канала АЦП,
 *  - включает/выключает LD4 по сравнению LDR с порогом POT
 *    c гистерезисом,
 *  - шлёт в UART строки "ldr thr led\n" для Arduino Serial Plotter.
 */

#include "my_light.h"
#include "adc.h"
#include "my_uart.h"
#include "main.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>

extern ADC_HandleTypeDef hadc1;

// Гистерезис в отсчётах АЦП (0..4095)
#define LIGHT_HYSTERESIS        20U
// Период вывода в плоттер (мс)
#define LIGHT_PLOT_PERIOD_MS    50U

static uint8_t  s_led_state    = 0;   // текущее состояние LED (0/1)
static uint32_t s_last_plot_ms = 0;   // время последнего вывода в плоттер

// --- локальные прототипы ---
static uint8_t  read_adc_pair(uint16_t *ldr_raw, uint16_t *thr_raw);
static void     update_led(uint16_t ldr, uint16_t thr);
static void     send_plot_line(uint16_t ldr, uint16_t thr, uint8_t led);

// Инициализация автомата: гасим LED и сбрасываем таймер вывода.
void Light_Init(void)
{
    s_led_state    = 0;
    s_last_plot_ms = 0;

    // Гасим зелёный светодиод LD4
    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
}

// Периодическая задача автомата: опрос АЦП, логика, вывод в UART.
void Light_Task(void)
{
    uint16_t ldr = 0, thr = 0;

    // Читаем оба канала (LDR и POT)
    if (!read_adc_pair(&ldr, &thr))
    {
        // Если что-то не так с АЦП — подождём и попробуем ещё раз
        HAL_Delay(10);
        return;
    }

    // Обновляем состояние светодиода с гистерезисом
    update_led(ldr, thr);

    // Периодический вывод трёх значений в Arduino Plotter
    uint32_t now = HAL_GetTick();
    if ((now - s_last_plot_ms) >= LIGHT_PLOT_PERIOD_MS)
    {
        s_last_plot_ms = now;
        send_plot_line(ldr, thr, s_led_state);
    }
}

/*
 * Читаем два канала по очереди, каждый раз перенастраивая ADC:
 *  - сначала CH1 (PA1, LDR),
 *  - затем CH3 (PA3, POT).
 *
 * Такой подход проще и надёжнее, чем аппаратное сканирование
 * с двумя ранками, для учебной задачи и малого частоты опроса.
 */
static uint8_t read_adc_pair(uint16_t *ldr_raw, uint16_t *thr_raw)
{
    if (!ldr_raw || !thr_raw) return 0;

    ADC_ChannelConfTypeDef sConfig = {0};

    // --- 1) LDR: ADC_CHANNEL_1 (PA1) ---
    sConfig.Channel      = ADC_CHANNEL_1;
    sConfig.Rank         = 1;
    sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;

    if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
        return 0;

    if (HAL_ADC_Start(&hadc1) != HAL_OK)
        return 0;

    if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        return 0;
    }

    *ldr_raw = (uint16_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);

    // --- 2) POT: ADC_CHANNEL_3 (PA3) ---
    sConfig.Channel      = ADC_CHANNEL_3;
    sConfig.Rank         = 1;  // снова как единственный канал
    sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;

    if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
        return 0;

    if (HAL_ADC_Start(&hadc1) != HAL_OK)
        return 0;

    if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        return 0;
    }

    *thr_raw = (uint16_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);

    return 1;
}

/*
 * Гистерезисный автомат:
 *  - включаем LED, если ldr > thr + HYST (стало темно),
 *  - выключаем, если ldr < thr - HYST (стало светлее).
 *
 * Таким образом избегаем дрожания на границе срабатывания.
 */
static void update_led(uint16_t ldr, uint16_t thr)
{
    uint16_t thr_on  = (thr > LIGHT_HYSTERESIS) ? (thr - LIGHT_HYSTERESIS) : 0;
    uint16_t thr_off = (thr + LIGHT_HYSTERESIS < 4095) ? (thr + LIGHT_HYSTERESIS) : 4095;

    if (!s_led_state)
    {
        // LED OFF → условие включения (темно)
        if (ldr > thr_off)
        {
            s_led_state = 1;
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
        }
    }
    else
    {
        // LED ON → условие выключения (стало светлее)
        if (ldr < thr_on)
        {
            s_led_state = 0;
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
        }
    }
}

/*
 * Формирует строку для Arduino Serial Plotter:
 *   "ldr thr led\n"
 * где:
 *   ldr — сырое значение с фоторезистора (0..4095),
 *   thr — сырое значение порога с потенциометра (0..4095),
 *   led — состояние светодиода (0 или 1).
 */
static void send_plot_line(uint16_t ldr, uint16_t thr, uint8_t led)
{
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%u %u %u\n",
                     (unsigned)ldr, (unsigned)thr, (unsigned)led);
    if (n > 0)
        MyUART_SendString(buf);
}
