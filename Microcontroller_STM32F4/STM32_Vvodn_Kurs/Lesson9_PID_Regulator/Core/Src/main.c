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
  Подключение FTDI к плате (USART2, PA2/PA3):
    STM32 PA2 (TX) → RX FTDI
    STM32 PA3 (RX) → TX FTDI  (опционально)
    GND STM32      → GND FTDI

  Схема RC-цепочки:
    PB8 (TIM10_CH1 PWM) → [R 10кОм] → PA1 (ADC1_IN1)
                                             │
                                          [C 1мкФ]
                                             │
                                            GND
  Подключение выходов энкодера PC6, PB5

  Канал TIM1_CH1-> PE9
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "fatfs.h"
#include "i2c.h"
#include "i2s.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "usb_device.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app.h"
#include "math.h"
#include "regulator.h"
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
uint16_t adc_value = 0;
float fb_voltage = 0;		//измеренное напряжение на выходе- реальное в данный момент
float target_voltage = 0.5f; //желаемое напряжение на выходе
float i_part = 0;
uint32_t ccr1_value = 0;   // для отладки

regulator_t reg = {

	//	.kI = 0,		//для вар 5 + 7 вначале всегда ставим .kI = 0,
						//а .kP большой = 2000.0f чтобы было перерегулирование
	//потом стмотрим, ,а уже затем можно добавлять интергальный коэыфф kI, и играть
	//с этими коэффицентами
		.kI = 100,		//для вар 6
	//	.kP = 1000.0f / 3.3f, //для вар 5 + 6
		.kP = 1000.0f / 3.3f, //для вар 7
		.output_max = 1000,
		.output_min = 0,
		.target = & target_voltage,
		.feedback = & fb_voltage
	//если вообще не инициализировали ни одной переменной массива или структуры, то там будет мусор,
	//если инициализировали не все переменные, то оставшиеся по правилам языка C будут инициализорованны 0-ми
	//это касается и структур и массивов
};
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
  MX_TIM3_Init();
  MX_FATFS_Init();
  MX_USB_DEVICE_Init();
  MX_TIM5_Init();
  MX_TIM1_Init();
  MX_ADC2_Init();
  /* USER CODE BEGIN 2 */

  //-------------------------------------------------------------
  //Общее:
  //-------------------------------------------------------------
  HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);	// Запускаем таймер 1

  TIM1 ->CCR1 = 1000;


  //-------------------------------------------------------------

  //весь код внутри  функции while(1) убрать HAL_Delay(1); вместо него
  //выполнять раз в секунду  по флагу таймера, после выполнения сбрасывать флаг
  //(настроить глобальные перрывания), перед
  //HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);	// Запускаем таймер 1,
  //добавить выше над HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  //вот такой вызов HAL_TIM_Bsae_Start(&htim1, TIM_CHANNEL_1);

  //Отключить //MX_USB_DEVICE_Init();выше!!! активация будет в app_init();

  //app_init();   /* TIM5 + PWM + энкодер + FATfs + CSV + запуск USB */
  //-------------------------------------------------------------


  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  //-------------------------------------------------------------
	  //Общее:
	  //-------------------------------------------------------------
	  HAL_ADC_Start(&hadc2);
	  HAL_ADC_PollForConversion(&hadc2, 1); // преобразование в течение 1 мс
	  adc_value = HAL_ADC_GetValue(&hadc2);
	  fb_voltage = adc_value * 3.3f / 4095;
//-----------------------------------------------

	  //-------------------------------------------------------------
	  //Вариант 2:
	  //-------------------------------------------------------------
	  static int counter = 0;
	  counter ++;
	  if(counter < 30)
	  {
		  target_voltage = 2;
	  }
	  else if (counter < 60)
	  {
		  target_voltage = 1;
	  }
	  else
	  {
		  counter = 0;
	  }


//-----------------------------------------------

  	  //-------------------------------------------------------------
	  //Вариант 5 + 6:
	  //-------------------------------------------------------------
  	  regulator(& reg);

	  TIM1->CCR1 = (uint32_t)roundf(reg.output);

	  //-------------------------------------------------------------
	  //Общее:
	  //-------------------------------------------------------------
	  ccr1_value = TIM1->CCR1;   //  для отладки

//-----------------------------------------
			  //error * (100.0f / 3.3f);
//-----------------------------------------
	  //-------------------------------------------------------------
	  //Вариант 1 + 2 + 3 + 4 + 5 + 6:
	  //-------------------------------------------------------------
//	  float error = target_voltage - fb_voltage;
	  //Основной внешний момент влияющий на инерционность системы, это RC цепочки,
	  //нужно для их нейтрализации вводить какой то учет этого и
	  //в нашу внутреннюю систему

	  //float adding = error * (1000.0f / 3.3f); 			//для вар 1+2

	  //float adding = error * (250.0f / 3.3f); 	//для вар 3 ограничим отклик не полным
	  	  //диапазоном = 1000.0f, а какой то его частью = 500.0f

	  //float adding = error * (40.0f / 3.3f); 	//для вар 4 - это уже статическая ошибка
	  	  //здесь мы уже никогда не доходим до цели
//	  float adding = error * (100.0f / 3.3f); 	//для вар 5
/*
	  //-------------------------------------------------------------
	  //Вариант 1 + 2 + 3 + 4:
	  //-------------------------------------------------------------
	  if(TIM1 ->CCR1 + adding < 0)
	  {
		  TIM1 ->CCR1 = 0;
	  }
	  else if(TIM1 ->CCR1 + adding > TIM1 ->ARR + 1)
	  {
		  TIM1 ->CCR1 = TIM1 ->ARR + 1;
	  }
	  else
	  {
		  TIM1 ->CCR1 += roundf (adding);
	  }
*/
//--------------------------------------
	  HAL_Delay(1);
	//-------------------------------------------------------------
    //app_update();   /* энкодер → PWM → ADC → UART */
	//-------------------------------------------------------------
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
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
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
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
