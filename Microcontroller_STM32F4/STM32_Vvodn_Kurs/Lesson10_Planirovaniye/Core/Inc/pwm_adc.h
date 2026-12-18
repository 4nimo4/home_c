/* pwm_adc.h
 * Управление PWM (TIM10_CH1, PB8) и чтение ADC (ADC1_IN1, PA1).
 * Энкодер TIM3 — ручное управление яркостью.
 */

#ifndef PWM_ADC_H
#define PWM_ADC_H

#include "main.h"

/* Параметры PWM / энкодера --------------------------------------------------*/
#define LEVEL_MAX       110      /* логических ступеней яркости 0..110 */
#define PWM_ARR          99      /* ARR таймера TIM10 */
#define ENC_STEP_TICKS    4      /* тиков энкодера на один шаг уровня */
#define ENC_ARR        4095      /* ARR таймера TIM3 */
#define VDD_MV         2930u     /* питание МК в мВ (измеренное) */

/* Инициализация: запуск TIM5 (мкс), TIM10 PWM, TIM3 энкодер ---------------*/
void pwm_adc_init(void);

/* Вызывать в while(1): читает энкодер, обновляет PWM, шлёт UART ------------*/
void pwm_adc_update(void);

/* Одиночное чтение ADC1_IN1, возвращает 0..4095 ----------------------------*/
uint16_t pwm_adc_read_raw(void);

/* Прочитать ADC, усреднить N раз, вернуть мВ --------------------------------*/
uint32_t pwm_adc_read_mv(uint8_t n_avg);

/* Получить текущий duty (0..PWM_ARR) ----------------------------------------*/
int16_t pwm_adc_get_duty(void);

#endif /* PWM_ADC_H */
