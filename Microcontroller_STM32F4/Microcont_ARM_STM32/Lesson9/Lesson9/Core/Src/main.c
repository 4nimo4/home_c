/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************

  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "tim.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* Полупериод сети 50 Гц = 10 000 мкс, TIM2 тикает 1 МГц */
#define ZC_HALFPERIOD_US        10000U
/* Минимальная задержка: раньше открывать нельзя — оптопара ещё не заперлась */
#define PHASE_MIN_DELAY_US      800U
/* Максимальный «угол»: дальше открывать бессмысленно, мотор не тянет */
#define PHASE_MAX_DELAY_US      9200U
/* Длительность импульса на затвор (moc3021 + led оптрона) */
#define TRIAC_PULSE_US          100U
/* Игнорировать переходы через ноль чаще 8 мс — защита от дребезга */
#define ZC_DEBOUNCE_MS          5U
/* Период опроса АЦП */
#define ADC_POLL_MS             2U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
volatile uint32_t g_adc_raw        = 0U;     /* сырое значение АЦП 0…4095     */
volatile uint32_t g_delay_us       = PHASE_MAX_DELAY_US; /* задержка открытия  */
volatile uint8_t  g_dimmer_on      = 0U;     /* 0 — нагрузка выключена        */
volatile uint8_t  g_zc_seen        = 0U;     /* был хотя бы один переход ноля */
volatile uint32_t g_last_zc_tick   = 0U;     /* тик последнего перехода ноля  */
volatile uint32_t g_good_zc_count  = 0U;     /* счётчик валидных переходов    */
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
  MX_ADC1_Init();
  MX_TIM2_Init();
  /* USER CODE BEGIN 2 */
  HAL_ADC_Start(&hadc1);

  /* Светодиоды в исходное состояние: LD3 горит — питание есть */
  HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);

    /* Стартовое положение: считаем «максимум задержки» = минимум мощности */
    g_delay_us  = PHASE_MAX_DELAY_US;
    g_dimmer_on = 0U;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  static uint32_t last_poll = 0U;
	      static uint32_t filt       = 0U;
	      static uint32_t last_delay = 0U;

	      /* ---- 1. Опрос АЦП раз в ADC_POLL_MS мс ---- */
	      if ((HAL_GetTick() - last_poll) >= ADC_POLL_MS)
	      {
	        last_poll = HAL_GetTick();

	        if (HAL_ADC_PollForConversion(&hadc1, 5U) == HAL_OK)
	        {
	          uint32_t raw = HAL_ADC_GetValue(&hadc1);

	          /* Экспоненциальный фильтр: мягко, но быстро (коэффициент 1/8) */
	          filt = filt - (filt >> 3) + raw;   /* filt = 7/8*filt + raw */

	          g_adc_raw = filt >> 3;             /* результат фильтра */
	        }
	      }

	      /* ---- 2. Уставка → задержка открытия ---- */
	      /* Потенциометр в максимуме = полная мощность.
	         Потенциометр в минимуме = минимум мощности (но не 0, чтобы мотор крутился). */
	      {
	        uint32_t delay = PHASE_MAX_DELAY_US -
	                         ((g_adc_raw * (PHASE_MAX_DELAY_US - PHASE_MIN_DELAY_US)) / 4095U);

	        if (delay > PHASE_MAX_DELAY_US) delay = PHASE_MAX_DELAY_US;
	        if (delay < PHASE_MIN_DELAY_US) delay = PHASE_MIN_DELAY_US;

	        g_delay_us = delay;

	        /* ---- 3. Индикация относительного уровня мощности на LD4/LD5/LD6 ---- */
	        /* Больше мощность = меньше задержка = больше «открыт» симистор. */
	        uint32_t power = PHASE_MAX_DELAY_US - delay;  /* 0…9200 */

	        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, (power >  800U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
	        HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, (power > 3000U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
	        HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, (power > 6000U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
	      }

	      /* ---- 4. Мигание LD3 «сердцебиение» 1 Гц ---- */
	      {
	        static uint32_t blink_tick = 0U;
	        if ((HAL_GetTick() - blink_tick) >= 500U)
	        {
	          blink_tick = HAL_GetTick();
	          HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
	        }
	      }

	      /* ---- 5. Отладка: отслеживаем изменение уставки ---- */
	      if (last_delay != g_delay_us)
	      {
	        last_delay = g_delay_us;   /* здесь можно поставить точку останова */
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
/* ---------- Вызывается из EXTI0 (кнопка) и EXTI1 (детектор нуля) ---------- */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == BTN_ONOFF_Pin)
  {
    /* Кнопка Discovery: нажатие → +3,3 В → фронт нарастания */
    g_dimmer_on ^= 1U;

    if (g_dimmer_on == 0U)
    {
      /* Выключение: снимаем импульс и останавливаем таймер */
      HAL_TIM_Base_Stop_IT(&htim2);
      HAL_GPIO_WritePin(TRIAC_PULSE_GPIO_Port, TRIAC_PULSE_Pin, GPIO_PIN_RESET);
      HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
      HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
      HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);
    }
  }

  else if (GPIO_Pin == ZC_IN_Pin)
  {
    uint32_t now = HAL_GetTick();

    /* ---- Антидребезг: игнорируем повторные фронты ближе ZC_DEBOUNCE_MS ---- */
    if ((now - g_last_zc_tick) < ZC_DEBOUNCE_MS)
    {
      return;
    }
    g_last_zc_tick = now;
    g_zc_seen = 1U;
    g_good_zc_count++;

    /* Если нагрузка выключена — таймер не запускаем */
    if (g_dimmer_on == 0U)
    {
      return;
    }

    /* ---- Перезапуск One Pulse с новой задержкой ---- */
    __HAL_TIM_SET_AUTORELOAD(&htim2, g_delay_us);   /* 1 тик = 1 мкс */
    __HAL_TIM_SET_COUNTER(&htim2, 0U);
    HAL_TIM_Base_Start_IT(&htim2);
  }
}

/* ---------- Вызывается из TIM2 (окончание задержки) ---------- */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance != TIM2)
  {
    return;
  }

  /* ---- Импульс на затвор симистора через MOC3021 ---- */
  HAL_GPIO_WritePin(TRIAC_PULSE_GPIO_Port, TRIAC_PULSE_Pin, GPIO_PIN_SET);

  /* Задержка ~100 мкс. На 168 МГц цикл ~6 нс, поэтому простой цикл надёжнее.
     DWT-циклы без включения счётчика не работают — используем грубый loop. */
  for (volatile uint32_t i = 0U; i < (TRIAC_PULSE_US * 28U); i++)
  {
    __NOP();
  }

  HAL_GPIO_WritePin(TRIAC_PULSE_GPIO_Port, TRIAC_PULSE_Pin, GPIO_PIN_RESET);
}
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
