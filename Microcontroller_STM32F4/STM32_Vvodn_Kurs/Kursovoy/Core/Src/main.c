/* ======================= main.c ======================= */
/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Точка входа лабораторного регулируемого источника питания.
  *
  * Модуль выполняет базовую инициализацию HAL, тактирования STM32F4 и
  * периферии, созданной CubeMX. После этого передаёт управление прикладному
  * модулю app: app_init() запускает прикладные подсистемы, а app_update()
  * непрерывно исполняет основную логику источника питания.
  *
  * Силовое управление, PID, обработка АЦП, TFT, UART и защита по току
  * находятся не в этом файле, а в специализированных модулях проекта.
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "dma.h"
#include "i2s.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* Добавили app.h, чтобы main.c мог запустить прикладной модуль лабораторного
 * источника питания и циклически вызывать его обновление. */
#include "app.h"

/* Оставлено для возможного форматирования диагностических сообщений.
 * В текущем main.c функции stdio непосредственно не используются. */
#include <stdio.h>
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

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* USER CODE END 0 */

/**
  * @brief  Главная точка входа программы.
  * @details Инициализирует HAL, системную частоту и периферию STM32.
  *          Затем запускает прикладной модуль app и бесконечно вызывает
  *          app_update(). Вся событийная логика источника питания выполняется
  *          внутри app_update() по флагу миллисекундного тика TIM2.
  * @retval int Недостижимое значение: главный цикл выполняется постоянно.
  */
int main(void)
{
  /* Инициализируем HAL, SysTick, Flash-интерфейс и состояние периферии. */
  HAL_Init();

  /* Настраиваем системную частоту от внешнего кварцевого генератора через PLL. */
  SystemClock_Config();

  /* Инициализируем периферию, сгенерированную CubeMX.
   * Порядок важен: до app_init() должны существовать GPIO, DMA, ADC, таймеры,
   * SPI для TFT и UART для диагностического журнала. */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_I2S3_Init();
  MX_ADC1_Init();
  MX_USART2_UART_Init();
  MX_TIM3_Init();
  MX_TIM5_Init();
  MX_TIM1_Init();
  MX_SPI2_Init();
  MX_TIM2_Init();

  /* Запускаем прикладные подсистемы: ADC DMA, PWM, энкодер, UART, TFT и TIM2. */
  app_init();

  /* Основной цикл намеренно не содержит задержек.
   * Частоту выполнения прикладной логики задаёт флаг g_tick_flag от TIM2. */
  while (1)
  {
    app_update();
  }
}

/**
  * @brief  Настраивает системную частоту микроконтроллера.
  * @details Использует HSE и PLL: SYSCLK = 168 МГц. Делители шин задают
  *          APB1 = 42 МГц и APB2 = 84 МГц. Эта конфигурация используется
  *          таймерами, UART, SPI, ADC и остальной периферией проекта.
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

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

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                              | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief  Обработчик критической ошибки HAL или конфигурации тактирования.
  * @details Запрещает прерывания и останавливает выполнение программы.
  *          Силовая часть должна быть дополнительно защищена аппаратно,
  *          поскольку в этом обработчике ШИМ явно не отключается.
  * @retval None
  */
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Обработчик ошибки параметров HAL при включённом USE_FULL_ASSERT.
  * @param  file Имя файла, в котором обнаружена ошибка.
  * @param  line Номер строки с ошибкой.
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* Добавили подавление предупреждений компилятора: параметры оставлены для
   * совместимости с HAL, но в лабораторной прошивке не выводятся в UART. */
  (void)file;
  (void)line;
}
#endif /* USE_FULL_ASSERT */
