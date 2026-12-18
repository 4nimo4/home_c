/*
 * my_file_LED.c
 *
 *  Created on: May 18, 2026
 *      Author: mikhail
 */
#include "my_file_LED.h"
#include "main.h"

//static int led_state = 1;

void led_blink()
{
	//LD4_Pin|LD3_Pin|LD5_Pin|LD6_Pin
/*
	HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, LED_ON_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, LED_OFF_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, LED_ON_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, LED_OFF_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, LED_ON_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, LED_OFF_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, LED_ON_VALUE);
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, LED_OFF_VALUE);
	HAL_Delay(100);
*/

/*
	HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
	HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, led_state);
	led_state = ! led_state;
	HAL_Delay(100);
*/

	HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin);
	HAL_Delay(100);
	HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin);
	HAL_Delay(100);

}

