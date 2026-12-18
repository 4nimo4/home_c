/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @file    board_config.h
  * @brief   Карта Flash и общие константы курсового загрузчика STM32F407VG.
  *
  *  Раскладка 1 МБ Flash (12 секторов по 16/64/128 КБ):
  *
  *   0x08000000 ┌───────────────────────────────┐
  *              │ Sector 0 (16 КБ) +            │
  *              │ Sector 1 (16 КБ) = 32 КБ     │  ← BOOTLOADER (этот проект)
  *   0x08008000 ├───────────────────────────────┤
  *              │ Sector 2..9                   │
  *              │ (16+16+64+128+128+128+128+128 = 736 КБ)│  ← APPLICATION
  *   0x080C0000 ├───────────────────────────────┤
  *              │ Sector 10 (128 КБ)            │  ← резерв (App2)
  *   0x080E0000 ├───────────────────────────────┤
  *              │ Sector 11 (128 КБ)            │  ← ЖУРНАЛ ПРИЧИН СБРОСА
  *   0x08100000 └───────────────────────────────┘
  *
  *  Секторы F4: 4×16 + 1×64 + 7×128 КБ.
  *  Загрузчику отданы первые два сектора по 16 КБ — с запасом под HAL,
  *  vsnprintf и отладочный вывод. Приложение начинается с Sector 2
  *  (0x08008000), что выровнено на границу сектора.
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ---- Приложение ----------------------------------------------------------- */
#define APP_BASE_ADDR     	(0x08008000UL)    /* Sector 2     */
//#define APP_MAX_SIZE      	(736UL * 1024UL) /* 0x080C0000 - 0x08008000 */
//#define APP_END_ADDR      	(APP_BASE_ADDR + APP_MAX_SIZE)

#define APP_STEP_MS   		120U	/* Шаг бегущего света, мс */
#define BTN_DEBOUNCE_MS  	30U		/* Антидребезг кнопки, мс */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* Порядок светодиодов: PD12 -> PD13 -> PD14 -> PD15 (по кругу) */
static GPIO_TypeDef * const s_led_port[4] = { GPIOD, GPIOD, GPIOD, GPIOD };
static const uint16_t        s_led_pin [4] = { GPIO_PIN_12, GPIO_PIN_13,
                                               GPIO_PIN_14, GPIO_PIN_15 };
static int8_t  s_idx  = 0;      /* текущий светодиод (0..3) */
static int8_t  s_step = +1;     /* направление: +1 вперёд, -1 назад */
static bool    s_prev_btn = false;  /* предыдущее состояние кнопки (антидребезг) */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void AllLedsOff(void);
static void LedSet(int idx);
static void SendText(const char *s);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void AllLedsOff(void)
{
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15,
                      GPIO_PIN_RESET);
}

static void LedSet(int idx)
{
    AllLedsOff();
    HAL_GPIO_WritePin(s_led_port[idx], s_led_pin[idx], GPIO_PIN_SET);
}

static void SendText(const char *s)
{
    /* HAL_UART_Transmit ждёт окончания передачи — строка уходит целиком */
    HAL_UART_Transmit(&huart2, (const uint8_t *)s, (uint16_t)strlen(s), 200);
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
	/* КРИТИЧНО: переносим таблицу векторов на приложение.
	     Иначе SysTick_Handler и USART2_IRQHandler уйдут по адресу 0x08000000
	     (таблица загрузчика) и приложение зависнет. */
	__disable_irq();
	  SCB->VTOR = APP_BASE_ADDR;
	  __DSB();
	  __ISB();
	  __enable_irq();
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
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  AllLedsOff();
   SendText("\r\n=== App1 running from 0x08008000 ===\r\n");
   SendText("Running light: PD12->PD13->PD14->PD15, B1 reverses.\r\n");
   s_idx  = 0;
   s_step = +1;

   /* Начальное состояние кнопки (нажатие = HIGH, схема B1/PA0 с R39) */
   s_prev_btn = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  /* 1. Бегущий свет: гасим текущий, зажигаем следующий */
	     AllLedsOff();
	     s_idx = (int8_t)((s_idx + s_step + 4) & 3);  /* (0..3) с модулем по 4 */
	     LedSet(s_idx);

	     /* 2. Проверяем кнопку B1 — каждое нажатие меняет направление */
	     bool btn = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET);
	     if (btn && !s_prev_btn) {            /* фронт нажатия */
	         HAL_Delay(BTN_DEBOUNCE_MS);      /* антидребезг */
	         if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) {
	             s_step = -s_step;            /* ← реверс */
	             SendText((s_step > 0) ? "dir -> forward\r\n"
	                                   : "dir -> reverse\r\n");
	         }
	     }
	     s_prev_btn = btn;

	     /* 3. Пауза шага (HAL_Delay использует SysTick — VTOR уже настроен) */
	     HAL_Delay(APP_STEP_MS);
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
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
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
