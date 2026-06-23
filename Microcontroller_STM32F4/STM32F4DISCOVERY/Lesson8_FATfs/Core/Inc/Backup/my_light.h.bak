/*
 *  my_light.h
 *
 *  Created on: Jun 15, 2026
 *      Author: mikhail
 *
 * Автомат освещения:
 *  - считывает освещённость с LDR на ADC1_IN1 (PA1),
 *  - считывает порог с потенциометра на ADC1_IN3 (PA3),
 *  - управляет светодиодом LD4 (PD12) с гистерезисом,
 *  - передаёт в UART строки формата "ldr thr led\n"
 *    для отображения в Arduino Serial Plotter.
 */

#ifndef INC_MY_LIGHT_H_
#define INC_MY_LIGHT_H_

#include <stdint.h>

/**
 * @brief Инициализация автомата освещения.
 *        Гасит LD4 и сбрасывает внутренние состояния.
 */
void Light_Init(void);

/**
 * @brief Периодическая задача автомата.
 *        Нужно вызывать в основном цикле:
 *        - опрашивает два канала АЦП,
 *        - пересчитывает состояние LED с гистерезисом,
 *        - периодически выводит "ldr thr led" в UART.
 */
void Light_Task(void);

#endif /* INC_MY_LIGHT_H_ */
