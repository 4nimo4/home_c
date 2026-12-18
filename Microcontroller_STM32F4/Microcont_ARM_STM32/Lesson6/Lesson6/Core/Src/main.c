/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  *  1. Для одиночных UART-команд (SLEEP/STOP/STANDBY/ALL) теперь печатается
  *     явная метка источника "=== UART Command: XXX ===", аналогично метке
  *     "=== B1 series: N click(s) ===" у кнопки.
  *  2. Вся "шумная" диагностика разбора boot-маркера (DR1/PWR_CSR/PWR_FLAG_SB
  *     и т.п.) переведена на UART_Diag*() — видна только при DIAG ON.
  *  3. Вместо раздельных строк теперь всегда печатается один компактный
  *     единообразный блок
  *     BOOT REPORT (источник загрузки, INITS, LSI, PREDIV, маркер DR1).
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "i2c.h"
#include "i2s.h"
#include "rtc.h"
#include "spi.h"
#include "usart.h"
#include "usb_host.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

  #include <stdio.h>
  #include <stdbool.h>
  #include <string.h>
  #include "uart_log.h"   /* логирование по UART: обычный вывод + диагностический (DIAG ON/OFF) */
  #include "bkp_log.h"     /* работа с backup-регистрами RTC (сохранение состояния между сбросами) */
  #include "power_modes.h" /* реализация режимов SLEEP / STOP / STANDBY */
  #include "button.h"      /* обработка кнопки USER: debounce + подсчёт серии кликов */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

  #define LED_PIN               LD4_Pin  /* зелёный */
  #define LED_PORT              GPIOD
  #define SLEEP_WAKEUP_SEC      10U      /* длительность каждого режима сна, сек */
  #define TIME_LOG_UART         50U      /* таймаут тишины UART (мс) — признак конца строки команды */

/* Адрес BKP DR1 напрямую — для чтения ДО инициализации hrtc.
 * RTC_BKP_DR1 = RTC_BASE + 0x50 + 4*1
 * Нужен, т.к. на шаге 0 (до HAL_Init/MX_RTC_Init) структуры HAL ещё не готовы,
 * а маркер "это был выход из STANDBY" нужно прочитать как можно раньше,
 * пока его не затёрла штатная инициализация RTC. */
#define BKP_DR1_RAW  (*((volatile uint32_t *)(RTC_BASE + 0x50U + 4U)))

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void MX_USB_HOST_Process(void);

/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* ------------------------------------------------------------
 * Разбор команды из терминала.
 * Сначала пробуем как служебную команду DIAG ON/OFF (без своей метки
 * источника — вывод о ней делает сам UART_HandleDiagCommand()).
 * Если это не DIAG — сравниваем с именами режимов и запускаем нужный
 * PWR_EnterXxx(), предварительно печатая метку "=== UART Command: XXX ===",
 * чтобы в логе было видно, что вход в режим произошёл именно по UART,
 * а не по кнопке.
 * ------------------------------------------------------------ */
static void HandleCommand(const char *cmd)
{
    /* сначала пробуем как diag-команду (без метки источника) */
    if (UART_HandleDiagCommand(cmd))
        return;

    if (strcmp(cmd, "SLEEP") == 0)
    {
        UART_SendString("\r\n=== UART Command: SLEEP ===\r\n");
        PWR_EnterSleep(SLEEP_WAKEUP_SEC);
    }
    else if (strcmp(cmd, "STOP") == 0)
    {
        UART_SendString("\r\n=== UART Command: STOP ===\r\n");
        PWR_EnterStop(SLEEP_WAKEUP_SEC);
    }
    else if (strcmp(cmd, "STANDBY") == 0)
    {
        UART_SendString("\r\n=== UART Command: STANDBY ===\r\n");
        PWR_EnterStandby(SLEEP_WAKEUP_SEC);
    }
    else if (strcmp(cmd, "ALL") == 0)
    {
        /* Последовательный прогон всех трёх режимов одной командой */
        UART_SendString("\r\n=== UART Command: ALL (SLEEP -> STOP -> STANDBY) ===\r\n");
        PWR_EnterSleep(SLEEP_WAKEUP_SEC);
        PWR_EnterStop(SLEEP_WAKEUP_SEC);
        PWR_EnterStandby(SLEEP_WAKEUP_SEC);
        /* Примечание: после PWR_EnterStandby() произойдёт перезапуск MCU,
         * поэтому строки после неё в рамках этого вызова не выполнятся —
         * выполнение продолжится заново с main() после пробуждения. */
    }
    else if (strcmp(cmd, "?") == 0)
    {
        UART_SendString("Commands: SLEEP | STOP | STANDBY | ALL | DIAG ON|OFF | ?\r\n");
    }
    else
    {
        UART_SendFmt("Unknown: '%s'\r\n", cmd);
    }
}

/* Убираем пробелы/табы в конце строки команды (пользователь мог случайно
 * добавить их при наборе в терминале) — иначе strcmp() с "SLEEP" и т.п.
 * не совпадёт. */
static void TrimTrailingWhitespace(char *s)
{
    size_t len = strlen(s);
    while (len > 0U && (s[len - 1] == ' ' || s[len - 1] == '\t'))
    {
        s[--len] = '\0';
    }
}
/* ------------------------------------------------------------
 * Колбэк серии коротких нажатий B1 (переопределяет __weak-версию
 * из button.c). Вызывается модулем button.c один раз ПОСЛЕ того,
 * как он уверенно досчитал, сколько кликов было сделано подряд
 * (т.е. окно ожидания повторного клика истекло):
 *   1 click  → SLEEP
 *   2 clicks → STOP
 *   3 clicks → STANDBY
 *   >3       → игнорируем, считаем "дребезгом"/случайностью
 * ------------------------------------------------------------ */
void button_on_series(uint8_t n)
{
    UART_SendFmt("\r\n=== B1 series: %u click(s) ===\r\n", (unsigned)n);
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
    /* Ждём, пока UART реально отправит строку выше, прежде чем уходить
     * в сон — иначе последние байты могут "обрезаться" при остановке клоков. */
    while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) == RESET) {}

    switch (n)
    {
        case 1: PWR_EnterSleep(SLEEP_WAKEUP_SEC);   break;
        case 2: PWR_EnterStop(SLEEP_WAKEUP_SEC);    break;
        case 3: PWR_EnterStandby(SLEEP_WAKEUP_SEC); break;
        default:
            UART_SendString("Too many clicks — ignored\r\n");
            break;
    }
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

	/* ШАГ 0: Читаем маркер STANDBY ДО любой инициализации.
	 *   Для доступа к BKP-регистрам нужны:
	 *     - тактирование PWR
	 *     - открытый backup-домен (DBP=1)
	 *     - включённый RTCEN
	 *   HAL_Init() ещё не вызван, поэтому читаем вручную (через макрос
	 *   BKP_DR1_RAW), напрямую по адресу регистра, в обход HAL/hrtc,
	 *   которые на этом этапе ещё не инициализированы. */

	    __HAL_RCC_PWR_CLK_ENABLE();
	    HAL_PWR_EnableBkUpAccess();

	    /* Сохраняем маркер ДО того как rtc.c сможет его изменить.
	     * Если RTC ещё не был сконфигурирован вообще (например, самый первый
	     * запуск платы) — RTCEN/выбор источника тактирования будут нулевыми,
	     * и тогда маркер читать бессмысленно (оставляем 0 => "холодный старт"). */
	    uint32_t standby_marker_raw = 0U;
	    if ((RCC->BDCR & RCC_BDCR_RTCEN) && (RCC->BDCR & (3U << 8)))
	    {
	        standby_marker_raw = BKP_DR1_RAW;
	    }
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* ВАЖНО: UART инициализируем ДО RTC — иначе UART_SendString()
   * внутри MX_RTC_Init() ничего не выведет (UART не настроен).
   * Поэтому порядок инициализации периферии изменён вручную относительно
   * того, что обычно генерирует CubeMX. */
  	MX_GPIO_Init();
    MX_I2C1_Init();
    MX_I2S3_Init();
    MX_SPI1_Init();
    MX_USB_HOST_Init();

      MX_USART2_UART_Init();   /* ← перенесён сюда из стандартного порядка */
      UART_LogInit();
      UART_LogUartReady();     /* ← переключает логгер в прямой режим и сбрасывает буфер */
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */

  MX_RTC_Init();
  /* USER CODE BEGIN 2 */

  /* ── Сервисы ─────────────────────────────────────────────────────── */

      PWR_Init();   /* включает DWT, настраивает NVIC — Bkp_Init() сюда НЕ входит */
      button_init();

      /* boot_warm — признак того, что мы проснулись из STANDBY (маркер в DR1
       * совпал с заранее известной константой STANDBY_MARKER), а не просто
       * включились с нуля или перезагрузились по Reset/power-on. */
      uint8_t boot_warm    = (standby_marker_raw == STANDBY_MARKER) ? 1U : 0U;
      /* inits_before — флаг RTC_ISR_INITS: показывает, инициализирован ли
       * календарь RTC "по-настоящему" (backup-домен не терял питание). */
      uint8_t inits_before = (RTC->ISR & RTC_ISR_INITS) ? 1U : 0U;

      /* ── Проверка согласованности: маркер STANDBY vs реальное состояние RTC ──
           * Если DR1 говорит "это STANDBY wake", а RTC_ISR_INITS=0 (календарь
           * не инициализирован — т.е. backup-домен на самом деле сбрасывался),
           * значит маркер "врёт" (или DR1 был испорчен чем-то другим).
           */
          if (boot_warm && !inits_before)
          {
        	  UART_DiagString("WARNING: STANDBY wake detected; calendar INITS=0. "
        	                      "RTC init will repair calendar without resetting "
        	                      "backup registers.\r\n");
          }

      /* Диагностика сырых значений маркера и регистра питания — видна
       * только при включённом DIAG ON, в обычном режиме не засоряет лог. */
      UART_DiagFmt("BOOT: DR1_raw=0x%08lX  PWR_CSR=0x%08lX\r\n",
                   (unsigned long)standby_marker_raw,
                   (unsigned long)PWR->CSR);

      /* PWR_FLAG_SB — аппаратный флаг "был выход из STANDBY", независимое от
       * нашего программного маркера DR1 подтверждение этого события. */
      uint8_t pwr_flag_sb = (__HAL_PWR_GET_FLAG(PWR_FLAG_SB) != RESET) ? 1U : 0U;

      if (boot_warm)
      {
          /* ── WARM BOOT: обрабатываем STANDBY wake ПЕРВЫМ делом,
           *    пока ничего больше не трогало DR6/DR1 ───────────── */
          if (pwr_flag_sb)
          {
        	  UART_DiagString("PWR_FLAG_SB: confirmed\r\n");
              __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
          }
          else
          {
        	  UART_DiagString("PWR_FLAG_SB: not set (reset without power loss)\r\n");
          }

          PWR_ReportStandbyWake();      /* ← читает DR6/DR9 (время входа/RTC-снимок) и логирует дельту */

          /* Возвращаем DR1 в "нейтральное" значение 0xBEEF, чтобы при
           * следующем обычном Reset (не после STANDBY) boot_warm не сработал
           * ошибочно. */
          HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, 0xBEEFU);
          UART_DiagString("BOOT: DR1 restored to 0xBEEF\r\n");
      }
      else
      {
          /* Холодный старт / обычный Reset — просто подчищаем возможные
           * "хвостовые" флаги PWR, чтобы они не мешали в будущем. */
          if (pwr_flag_sb)
              __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
          if (__HAL_PWR_GET_FLAG(PWR_FLAG_WU) != RESET)
              __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
      }

      /* ── Bkp_Init() теперь вызывается ПОСЛЕ разбора STANDBY wake ─────────
       * Порядок важен: если вызвать Bkp_Init() раньше, он может
       * переинициализировать/затереть backup-регистры (в т.ч. DIAG-флаг в
       * RTC_BKP_DR2) до того, как мы прочитали состояние после STANDBY. */
      Bkp_Init();
      UART_DiagInit();   /* восстанавливает состояние DIAG ON/OFF из RTC_BKP_DR2 */

      /* ── Компактный единый BOOT REPORT (всегда виден, независимо от DIAG) ──
       * Раньше эти данные выводились разрозненными строками, теперь собраны
       * в один блок для удобства чтения лога. */
      UART_SendString("========== BOOT REPORT ==========\r\n");
      UART_SendFmt   ("  Source     : %s\r\n",
                       boot_warm ? "WARM (STANDBY wake)" : "COLD");
      if (boot_warm)
      {
          UART_SendFmt("  PWR_FLAG_SB: %s\r\n",
                       pwr_flag_sb ? "confirmed" : "not set");
      }
      UART_SendFmt   ("  RTC INITS  : %lu   LSI: %s\r\n",
                       (unsigned long)((RTC->ISR & RTC_ISR_INITS) ? 1UL : 0UL),
                       (__HAL_RCC_GET_FLAG(RCC_FLAG_LSIRDY) ? "READY" : "NOT-READY"));
      UART_SendFmt   ("  PREDIV     : A=%lu S=%lu\r\n",
                       (unsigned long)hrtc.Init.AsynchPrediv,
                       (unsigned long)hrtc.Init.SynchPrediv);
      UART_SendFmt   ("  DR1 marker : 0x%08lX\r\n",
                       (unsigned long)standby_marker_raw);
      UART_SendString("==================================\r\n");

      UART_SendString("STATUS RUN\r\n");
      UART_SendString("Commands: SLEEP | STOP | STANDBY | ALL | DIAG ON|OFF | ?\r\n");

      HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
    while (1)
    {

    /* USER CODE END WHILE */
    MX_USB_HOST_Process();

    /* USER CODE BEGIN 3 */
    button_process();   /* debounce + подсчёт серии кликов кнопки USER (см. button.c) */

            /* ---- HEARTBEAT: мигание LED каждые 500 мс ----
             * Визуальный признак работы RUN-режима ("моргаем зелёным"). */
            static uint32_t hb_tick = 0U;
            if (HAL_GetTick() - hb_tick > 500U)
            {
                hb_tick = HAL_GetTick();
                HAL_GPIO_TogglePin(LED_PORT, LED_PIN);
            }

            /* ---- UART RX: чтение строки без блокировки ----
             * Символы накапливаются в line[] по мере прихода (неблокирующе,
             * по флагу RXNE). Конец команды определяется либо символом
             * перевода строки (\r или \n), либо по таймауту тишины
             * TIME_LOG_UART (50 мс) — на случай, если терминал не шлёт \r\n. */
            static char     line[32];
            static uint8_t  line_pos   = 0U;
            static uint32_t last_rx_ms = 0U;

            if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE) != RESET)
            {
                uint8_t ch = (uint8_t)(huart2.Instance->DR & 0xFFU);
                last_rx_ms = HAL_GetTick();

                if (ch == '\r' || ch == '\n')
                {
                    if (line_pos > 0U)
                    {
                        line[line_pos] = '\0';
                        TrimTrailingWhitespace(line);
                        HandleCommand(line);
                        line_pos = 0U;
                    }
                }
                else if (line_pos < (uint8_t)(sizeof(line) - 1U))
                {
                    line[line_pos++] = (char)ch;
                }
            }
            /* Таймаут: 50 мс тишины = конец строки */
            else if (line_pos > 0U && (HAL_GetTick() - last_rx_ms) > TIME_LOG_UART)
            {
                line[line_pos] = '\0';
                TrimTrailingWhitespace(line);
                HandleCommand(line);
                line_pos = 0U;
            }

        } /* while(1) */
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
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI
		  |RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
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
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK
		  |RCC_CLOCKTYPE_SYSCLK
          |RCC_CLOCKTYPE_PCLK1
		  |RCC_CLOCKTYPE_PCLK2;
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
	(void)file;
	(void)line;
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
