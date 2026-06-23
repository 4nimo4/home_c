/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  адаптер подключенный к USB - Устройство FTDI FT232R USB UART
  Подключение FTDI к плате
  Для STM32F407 Discovery при USART2 на PA2/PA3:

  STM32 PA2 (USART2_TX) → RX FTDI
  STM32 PA3 (USART2_RX) → TX FTDI (пока можно вообще не подключать, если только передаём с платы)
  Общий GND: GND STM32 → GND FTDI


  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "i2c.h"
#include "i2s.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
//-----------------------------------------------------------------------------------------------
#include "my_uart.h"
#include "my_light.h"
#include <stdio.h>
//-----------------------------------------------------------------------------------------------
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_I2C1_Init();
  MX_I2S3_Init();
  MX_SPI1_Init();
  MX_ADC1_Init();
  MX_USART2_UART_Init();
  MX_TIM10_Init();
  MX_TIM4_Init();
  /* USER CODE BEGIN 2 */

//  MyUART_Init();   // привязываем huart2 к нашему слою
//  Light_Init();    // гасим LED, сбрасываем состояние
//  HAL_TIM_Base_Start(&htim10);

//  HAL_TIM_Base_Start_IT(&htim10);

  HAL_TIM_Base_Start(&htim4); //нужно ли запускать HAL_TIM_Base_Start(&htim4);,если мы
  //запускаем HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2);, вроде как не нужно,ведь запуск
  //HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2); запускает и HAL_TIM_Base_Start(&htim4);, но есть нюансы
  //- не известно почему, но лучше один раз где то в начале запустить HAL_TIM_Base_Start(&htim4);

  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2); //LD3 – PD13 – TIM4_CH2

  uint16_t duty = 0;
  uint8_t state = 0;           // 0: вверх, 1: вниз, 2: пауза внизу

  //Если ARR = 0; то на выходе будет чистый 0
  //но если ARR = 100% то у нас заполнение буде блтзко к 100%, но всегда будет 1 провал,
  //равный 1 такту таймера (во время этого такта происходит сравнение-так всегда)
  //- (напрмер если 1 такт =1мс, то провал будет длительностью в 1мс),
  //это надо учитывать при разработке  TIM4 -> CRR2 = TIM4 -> ARR +1;
  //лучше никогда не указывать ARR = максимальному значению, а всегда отступать на примерно 5%
  //от верхней и нижней границы диапазона

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	 switch (state)
    {
    case 0: // плавно загорается
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, duty);
        duty++;
        if (duty >= 999) {
            duty = 999;
            state = 1;       // переходим к гашению
        }
        HAL_Delay(2);
        break;

    case 1: // плавно гаснет
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, duty);
        if (duty > 0) duty--;
        if (duty == 0) {
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0);
            state = 2;       // дошли до нуля — пауза
        }
        HAL_Delay(2);
        break;

    case 2: // пауза в погашенном состоянии
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0);
        HAL_Delay(500);      // здесь задаём длительность паузы (0.5 с)
        state = 0;           // снова начинаем зажигаться
        break;
    }
/*
	  if (__HAL_TIM_GET_FLAG(&htim10, TIM_FLAG_UPDATE)) // переполнение
    {
        __HAL_TIM_CLEAR_FLAG(&htim10, TIM_FLAG_UPDATE); // сброс флага
        HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin);     // раз в 0.5 c
    }
*/

	  //-----------------------------------------------------------------------------------------------
//	   Light_Task();   // всё общение с АЦП и Plotter — внутри
	  ///-----------------------------------------------------------------------------------------------
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
/*
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
	{
		if (htim->Instance == TIM10)
		{
			HAL_GPIO_TogglePin(LD6_GPIO_Port, LD6_Pin); // каждые 0.5 c
		}
	}
*/
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
	  // Мигаем красным светодиодом, показывая, что произошла ошибка
	  HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
	  HAL_Delay(200);
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
