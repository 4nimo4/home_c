/*
 * my_file_LED.c
 *
 *  Created on: May 27, 2026
 *      Author: mikhail
 */
#include "my_file_LED.h"
#include "main.h"

//static int led_state = 1;
int time_blink = 500;	//время паузы при моргании светодиодами


volatile uint8_t led_toggle_request = 0;  // флаг от прерывания

static void enable_port_clock(GPIO_TypeDef *port)	//Ручная настройка порта светодиода LD5, переинициализация после HAL_init
{
    if (port == GPIOA) __HAL_RCC_GPIOA_CLK_ENABLE();
    else if (port == GPIOB) __HAL_RCC_GPIOB_CLK_ENABLE();
    else if (port == GPIOC) __HAL_RCC_GPIOC_CLK_ENABLE();
    else if (port == GPIOD) __HAL_RCC_GPIOD_CLK_ENABLE();
    else if (port == GPIOE) __HAL_RCC_GPIOE_CLK_ENABLE();
    else if (port == GPIOF) __HAL_RCC_GPIOF_CLK_ENABLE();
    else if (port == GPIOG) __HAL_RCC_GPIOG_CLK_ENABLE();
    else if (port == GPIOH) __HAL_RCC_GPIOH_CLK_ENABLE();
}

void init_led(GPIO_TypeDef *port, uint16_t pin)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    enable_port_clock(port);

    GPIO_InitStruct.Pin   = pin;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(port, &GPIO_InitStruct);

    // Сразу погасим светодиод
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
}

void led_blink_button()
{
	//=====================================================================================
	// каждый раз при нажатии кнопки состояние LD5 меняется (вкл/выкл), без каких‑либо задержек
	//===================================================================================
	/*	if (led_toggle_request)
		    {
		        led_toggle_request = 0;
		        HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
		    }*/
	//==========================================================================

	//мигнуть один раз с задержкой
	//===================================================================================
	if (led_toggle_request)
		 {
		     led_toggle_request = 0;
		     HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
		     HAL_Delay(time_blink);
		     HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
		 }
	//==========================================================================
}
//Обработчик прерываний
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == GPIO_PIN_0)   // проверяем, что сработала нужная линия кнопка на PA0 (EXTI0)
    {
        led_toggle_request = 1; // Подняли флаг , что нажалась кнопка
    }
}

void led_blink() // Моргаем всеми 4мя светодиодами
	{/*
		HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
		HAL_Delay(time_blink);
		HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin);
		*/
	}



