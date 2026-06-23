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

  	// Фрагменты для main.c (CubeMX, STM32F407, SYSCLK = 168 МГц)
	// Пины по схеме:
	//  - PB8  -> TIM10_CH1 (PWM, светодиод через R+С на GND, точка узла на PA1)
	//  - PA1  -> ADC1_IN1 (измерение сглаженного PWM)
	//  - TIM3 -> энкодер (пины выставьте в CubeMX как на вашей плате)
	//  - PA2  -> USART2_TX (115200 бод)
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

#include <stdio.h>
#include <string.h>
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

// Текущий логический уровень яркости светодиода (0..LEVEL_MAX).
// Меняется при вращении энкодера.
static int8_t   g_level      = 0;

// Текущее значение заполнения PWM (значение, которое пишем в CCR1 TIM10).
// Диапазон 0..PWM_ARR.
static int16_t  g_pwm_duty   = 0;

// Последнее прочитанное значение счётчика таймера TIM3 (энкодер).
// Нужно, чтобы считать приращение delta = cur_enc - g_last_enc.
static uint16_t g_last_enc   = 0;

// Накопитель тиков энкодера. Мы не реагируем на каждый тик,
// а копим их и считаем, что один "шаг" уровня = ENC_STEP_TICKS тиков.
static int32_t  g_enc_acc    = 0;     // накопитель тиков энкодера

// Константа: максимальное значение счётчика таймера TIM3 (ARR).
// Нужна для правильной обработки переполнения/зацикливания счётчика.
const int32_t ENC_ARR = 4095;		 // ARR у TIM3

// Максимальное количество логических уровней яркости LED.
// Реальные уровни: 0..LEVEL_MAX.
#define LEVEL_MAX 110                 // сколько ступеней яркости

// Максимальное значение счётчика таймера TIM10 (ARR).
// То есть у нас PWM duty может быть от 0 до PWM_ARR
#define PWM_ARR   99                 // ARR у TIM10

// Сколько тиков энкодера считать одним "шагом" изменения уровня яркости.
// Например, 4 тика энкодера = 1 изменение g_level на +1/-1.
#define ENC_STEP_TICKS 4             // сколько тиков энкодера считать одним шагом

#define VDD_MV 2930u   // измеренное питание микроконтроллера в мВ

// Объявления дескрипторов периферии, которые создал CubeMX.
extern TIM_HandleTypeDef htim10;
extern TIM_HandleTypeDef htim3;
extern ADC_HandleTypeDef hadc1;
extern UART_HandleTypeDef huart2;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

// Одноразовое чтение АЦП с входа PA1 (канал ADC1_IN1).
// Возвращает "сырое" 12‑битное значение 0..4095.
static uint16_t ADC1_Read_PA1(void)
{
    uint16_t value = 0;

    HAL_ADC_Start(&hadc1);                              // запустить преобразование
    if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK) // ждать завершения до 10 мс
    {
        value = (uint16_t)HAL_ADC_GetValue(&hadc1);     // прочитать результат 0..4095
    }
    HAL_ADC_Stop(&hadc1);                               // остановить АЦП (одиночный режим)
    return value;
}

// Отправка нуль‑терминированной строки по UART2.
// Используется для вывода измерений в терминал.
static void UART_Print(const char *s)
{
    HAL_UART_Transmit(&huart2, (uint8_t*)s, (uint16_t)strlen(s), 100);
}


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
  /* USER CODE BEGIN 2 */

  // Запуск генерации PWM на TIM10_CH1 (PB8, светодиод).
  HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1);

  // Запуск таймера TIM3 в режиме энкодера (подсчёт тиков от ротари-энкодера).
  HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL);

  // Установим стартовое заполнение PWM (CCR1) равным текущему g_pwm_duty.
  // На старте g_pwm_duty = 0 → светодиод погашен.
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, (uint32_t)g_pwm_duty);

  // Обнулим счётчик таймера TIM3 (начальное положение энкодера считаем за 0).
  __HAL_TIM_SET_COUNTER(&htim3, 0);
  g_last_enc = 0;	// Последнее прочитанное значение счётчика таймера TIM3 (энкодер).

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
while (1)
  {
    // 1) читаем энкодер и накапливаем тики

    // Текущее значение счётчика TIM3 (энкодер).
    int32_t cur_enc = (int32_t)__HAL_TIM_GET_COUNTER(&htim3);

    // Приращение тиков с прошлого раза.
    int32_t delta   = cur_enc - (int32_t)g_last_enc;

    // Учёт переполнения счётчика TIM3 (зацикливание от 4095 к 0 и обратно).
    if (delta >  (ENC_ARR / 2))
    	delta -= (ENC_ARR + 1);
    if (delta < -(ENC_ARR / 2))
    	delta += (ENC_ARR + 1);

    // Сохраняем текущее значение как "предыдущее" для следующей итерации.
    g_last_enc = (uint16_t)cur_enc;

    // Накопление всех тиков в g_enc_acc.
    // Мы потом будем конвертировать их в шаги уровней (g_level).
    g_enc_acc += delta;

    // 2) преобразуем накопленные тики в шаги уровня

    // Флаг: изменился ли уровень яркости на этой итерации.
    int8_t changed = 0;

    // Если накопленных тиков достаточно для движения ВПЕРЁД
    // (>= ENC_STEP_TICKS), делаем шаг уровня +1
    // и вычитаем из накопителя ENC_STEP_TICKS.
    while (g_enc_acc >= ENC_STEP_TICKS)
    {
        if (g_level < LEVEL_MAX)
        {
            g_level++;   // увеличиваем логический уровень яркости
            changed = 1; // отметили, что уровень изменился
        }
        g_enc_acc -= ENC_STEP_TICKS;
    }

    // Аналогично для движения НАЗАД — пока тиков достаточно в минус,
    // уменьшаем уровень на 1 и компенсируем накопитель.
    while (g_enc_acc <= -ENC_STEP_TICKS)
    {
        if (g_level > 0)
        {
            g_level--;   // уменьшаем уровень яркости
            changed = 1; // отметили изменение
        }
        g_enc_acc += ENC_STEP_TICKS;
    }

    // 3) если уровень изменился хоть раз — обновляем PWM и шлём ОДНУ строку
    if (changed)
    {
        // Линейное соответствие уровня -> PWM duty.
        // x = 0..1, где 0 — минимум, 1 — максимум (LEVEL_MAX).
        float x = (float)g_level / (float)LEVEL_MAX;   // 0..1

        // Переводим нормированный уровень x в значение CCR1 (0..PWM_ARR).
        g_pwm_duty = (int16_t)(PWM_ARR * x);

        // Записываем новое заполнение в таймер TIM10 (канал 1).
        __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, (uint32_t)g_pwm_duty);

        // Усредняем показания АЦП по нескольким измерениям,
        // чтобы уменьшить шум.
        uint32_t sum = 0;
        const int N = 8;                 // количество выборок для усреднения
        for (int i = 0; i < N; i++)
        {
            sum += ADC1_Read_PA1();
        }
        uint16_t adc_raw = (uint16_t)(sum / N);        // среднее сырое значение 0..4095

        // Переводим сырое значение в милливольты при Vref=3.3 В.
        uint32_t mv      = (uint32_t)adc_raw * VDD_MV / 4095;

        // Формируем строку для вывода в терминал:
        // текущий уровень, duty, сырое АЦП и напряжение в мВ.
        char buf[64];

        // переводим мВ в В
        float v = mv / 1000.0f;

        int n = snprintf(buf, sizeof(buf),
                         "level=%d V=%.3f \r\n",
                 (unsigned long)mv, v);
        if (n > 0)
            UART_Print(buf);             // отправляем строку по UART
    }

    // Небольшая задержка, чтобы не крутить цикл на полную частоту.
    HAL_Delay(1);

    /* USER CODE END WHILE */
  }
    /* USER CODE BEGIN 3 */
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
