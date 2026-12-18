/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body — планировщик задач + очередь событий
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


  ДЗ: создать механизм очереди (queue_t) для передачи данных между задачами.
      Данные хранятся статически внутри модуля, наружу торчит только API.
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
#include "tasks.h"   // планировщик задач
#include "queue.h"   // механизм очереди (FIFO кольцевой буфер)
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
int button_state = 0;  // текущее состояние кнопки (0 — отпущена, 1 — нажата)

/*
 * Очередь событий кнопки.
 * task_3 (producer) — кладёт события нажатия/отпускания в очередь.
 * task_1 (consumer) — читает из очереди и управляет светодиодом LD4.
 * Такой подход разделяет логику опроса кнопки и реакции на неё.
 */
queue_t q1;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/*
 * task_0 — мигание светодиода LD3 (оранжевый).
 * Вызывается планировщиком каждые 250 мс.
 * scheduler_delay() устанавливает задержку до следующего вызова.
 */
void task_0()
{
    HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
    scheduler_delay(250);  // следующий вызов через 250 мс
}

/*
 * task_3 — опрос кнопки B1 (producer).
 * Вызывается каждые 10 мс (антидребезг).
 * Реагирует только на ИЗМЕНЕНИЕ состояния — кладёт событие в очередь q1.
 * prev_state = -1 — заведомо несуществующее значение для первого сравнения.
 */
void task_3()
{
    static int prev_state = -1;  // предыдущее состояние кнопки

    button_state = HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin);

    if (button_state != prev_state)          // состояние изменилось?
    {
        queue_push(&q1, button_state);       // положить событие в очередь
        prev_state = button_state;           // запомнить новое состояние
    }

    scheduler_delay(10);  // следующий опрос через 10 мс
}

/*
 * task_1 — реакция на кнопку, управление LD4 (consumer).
 * Вызывается каждые 10 мс.
 * Читает события из очереди q1 и устанавливает состояние светодиода LD4.
 *
 * Принцип работы кольцевого буфера (queue):
 *   push: head двигается вперёд →
 *   pop:  tail двигается вперёд →
 *   Когда head/tail доходит до конца — начинает сначала (% QUEUE_SIZE)
 */
void task_1()
{
    if (queue_has_new_data(&q1))                              // есть новые события?
    {
        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin,
                          queue_pop(&q1));                    // читаем событие и применяем
    }

    scheduler_delay(10);  // следующий вызов через 10 мс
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

    /* MCU Configuration------------------------------------------------------*/

    /* Сброс периферии, инициализация Flash и SysTick */
    HAL_Init();

    /* USER CODE BEGIN Init */
    /* USER CODE END Init */

    /* Настройка системного тактирования */
    SystemClock_Config();

    /* USER CODE BEGIN SysInit */
    /* USER CODE END SysInit */

    /* Инициализация всей настроенной периферии */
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

    /*
     * Регистрация задач в планировщике.
     * Порядок добавления не влияет на приоритет —
     * все задачи выполняются по таймеру через scheduler_delay().
     */
    scheduler_add(task_0);   // мигание LD3, каждые 250 мс
    scheduler_add(task_1);   // реакция на кнопку → LD4, каждые 10 мс
    scheduler_add(task_3);   // опрос кнопки B1, каждые 10 мс

    /* USER CODE END 2 */

    /* Infinite loop */
    /* USER CODE BEGIN WHILE */
    while (1)
    {
        scheduler_run();  // запуск планировщика — опрашивает все задачи по таймеру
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

    /* Настройка внутреннего регулятора напряжения */
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    /*
     * Источник тактирования: внешний кварц HSE 8 МГц.
     * PLL умножает до 168 МГц (PLLM=8, PLLN=336, PLLP=2).
     * PLLQ=7 — для USB (48 МГц).
     */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState       = RCC_HSE_ON;
    RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLM       = 8;
    RCC_OscInitStruct.PLL.PLLN       = 336;
    RCC_OscInitStruct.PLL.PLLP       = RCC_PLLP_DIV2;
    RCC_OscInitStruct.PLL.PLLQ       = 7;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    /*
     * Шины: SYSCLK = 168 МГц, AHB = 168 МГц,
     * APB1 = 42 МГц (/4), APB2 = 84 МГц (/2).
     * FLASH_LATENCY_5 — 5 тактов ожидания для 168 МГц.
     */
    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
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
  * @brief  Обработчик критических ошибок.
  *         Запрещает прерывания и мигает красным светодиодом LD5.
  * @retval None
  */
void Error_Handler(void)
{
    /* USER CODE BEGIN Error_Handler_Debug */
    __disable_irq();  // запрещаем все прерывания — состояние не восстановить
    while (1)
    {
        HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);  // мигаем красным LD5 — сигнал ошибки
        HAL_Delay(200);
    }
    /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Вызывается при провале assert_param().
  *         Выводит имя файла и номер строки где произошла ошибка.
  * @param  file: указатель на имя файла
  * @param  line: номер строки
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
    /* USER CODE BEGIN 6 */
    /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
