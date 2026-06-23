/*
 * my_file_LED.h
 *
 *  Created on: May 18, 2026
 *      Author: mikhail
 */

#ifndef INC_MY_FILE_LED_H_
#define INC_MY_FILE_LED_H_
#include "main.h"

#define LED_ON_VALUE 1	// Вкл светодиод
#define LED_OFF_VALUE 0	// Выкл светодиод

extern volatile uint8_t led_toggle_request;

void led_blink_button();
void led_blink();
void init_led(GPIO_TypeDef *port, uint16_t pin);
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);

#endif /* INC_MY_FILE_LED_H_ */
