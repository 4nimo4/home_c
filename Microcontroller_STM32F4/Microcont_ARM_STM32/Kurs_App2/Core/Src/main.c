/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @brief   App2 v2.0: два режима мигания всеми 4 LED, переключение по B1.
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
#include "tim.h"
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
#define APP_BASE_ADDR      (0x08008000UL)    /* Sector 2 */

/* ---- App2 v3.0 (TIM4 PWM) ---------------------------------------------- */
#define BTN_DEBOUNCE_MS      30U    /* антидребезг B1, мс          */
#define RAMP_STEP_MS         40U    /* шаг изменения яркости, мс    */
#define RAMP_FULL_MS        900U    /* 0→100% за 900 мс             */
#define BLINK_ON_MS         500U    /* BLINK: горим                 */
#define BLINK_OFF_MS        500U    /* BLINK: не горим              */

#define PWM_MAX             255U    /* == htim4.Init.Period         */
#define PWM_CH_ALL          (TIM_CHANNEL_1 | TIM_CHANNEL_2 | TIM_CHANNEL_3 | TIM_CHANNEL_4)
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
typedef enum {
    MODE_RAMP  = 0,     /* плавный треугольник 0→255→0 (настоящий ШИМ)  */
    MODE_BLINK,         /* все 4 LED ON/OFF                              */
    MODE_COUNT
} AppMode_t;

static AppMode_t s_mode     = MODE_RAMP;
static bool      s_prev_btn = false;
static uint8_t   s_duty     = 0;      /* яркость 0..255            */
static int8_t    s_dir      = +1;     /* вверх / вниз              */
static bool      s_blink_on = false;  /* текущее состояние BLINK   */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void SetAllDuty(uint8_t duty);
static void SendText(const char *s);
static bool BtnPressedEdge(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* Записать скважность (0..255) во все 4 канала TIM4 разом */
static void SetAllDuty(uint8_t duty)
{
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, duty);
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, duty);
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, duty);
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_4, duty);
}

static void SendText(const char *s)
{
    HAL_UART_Transmit(&huart2, (const uint8_t *)s, (uint16_t)strlen(s), 200);
}

/* true ровно один раз на нажатие B1 (фронт + антидребезг) */
static bool BtnPressedEdge(void)
{
    bool now  = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET);
    bool edge = false;
    if (now && !s_prev_btn) {
        HAL_Delay(BTN_DEBOUNCE_MS);
        if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) {
            edge = true;
        }
    }
    s_prev_btn = now;
    return edge;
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
  MX_TIM4_Init();
  /* USER CODE BEGIN 2 */
  /* Запуск 4 ШИМ-каналов. SCB->VTOR уже перенесён в USER CODE 1. */
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2);
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3);
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_4);
  SetAllDuty(0);

  SendText("\r\n=== App2 v3.0 (TIM4 PWM) running from 0x08008000 ===\r\n");
  SendText("Mode1 RAMP (0..100%), Mode2 BLINK, B1 toggles.\r\n");

  s_mode      = MODE_RAMP;
  s_duty      = 0;
  s_dir       = +1;
  s_blink_on  = false;
  s_prev_btn  = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  /* 1. Переключение режима по B1 */
	  if (BtnPressedEdge()) {
	      s_mode = (AppMode_t)((s_mode + 1) % MODE_COUNT);
	      SetAllDuty(0);
	      s_duty      = 0;
	      s_dir       = +1;
	      s_blink_on  = false;
	      SendText(s_mode == MODE_RAMP ? "mode -> RAMP\r\n"
	                                   : "mode -> BLINK\r\n");
	  }

	  /* 2. Отрисовка режима */
	  if (s_mode == MODE_RAMP) {
	      /* Плавный «треугольник» 0 → 255 → 0, шаг ≈ 11 за 40 мс */
	      uint8_t step = (uint8_t)((PWM_MAX * RAMP_STEP_MS) / RAMP_FULL_MS);  /* ≈11 */
	      if (step == 0) step = 1;

	      if (s_dir > 0) {
	          if ((uint16_t)s_duty + step >= PWM_MAX) {
	              s_duty = PWM_MAX;
	              s_dir  = -1;
	          } else {
	              s_duty = (uint8_t)(s_duty + step);
	          }
	      } else {
	          if (s_duty <= step) {
	              s_duty = 0;
	              s_dir  = +1;
	          } else {
	              s_duty = (uint8_t)(s_duty - step);
	          }
	      }
	      SetAllDuty(s_duty);
	      HAL_Delay(RAMP_STEP_MS);
	  } else {
	      s_blink_on = !s_blink_on;
	      SetAllDuty(s_blink_on ? PWM_MAX : 0);
	      HAL_Delay(s_blink_on ? BLINK_ON_MS : BLINK_OFF_MS);
	  }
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
