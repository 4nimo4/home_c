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
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "board_config.h"
#include "reset_cause.h"
#include "hex_parser.h"
#include "hex_constants.h"
#include "flash_drv.h"
#include "app_jump.h"
#include "boot_leds.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {
    BOOT_IDLE = 0,
    BOOT_WAIT_CMDLINE,      /* ждём строку HEX или команду по UART           */
    BOOT_PROGRAMMING,       /* идёт запись во Flash                          */
    BOOT_DONE               /* получили EOF, можно прыгать в приложение      */
} BootState_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* Таймаут ожидания начала передачи, мс */
#define BOOT_START_TIMEOUT_MS   3000U
/* Максимум строк в одной передаче (защита от зависания) */
#define BOOT_MAX_LINES          2048U
/* Диапазон, в который должны попадать адреса записей данных */
#define FLASH_APP_BEGIN         APP_BASE_ADDR
#define FLASH_APP_END           APP_END_ADDR
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* Буфер приёма одной строки Intel HEX (максимум ~521 символ, берём с запасом) */
static char     s_line_buf[600];
static uint16_t s_line_len = 0;
static bool s_log_saved_ok = false;
static bool hold_boot = false;

/* Состояние загрузчика */
static BootState_t s_state          = BOOT_IDLE;
static uint16_t    s_upper          = 0;     /* верхнее слово для Hex_ApplyRecord */
static uint32_t    s_bytes_written  = 0;
static uint32_t    s_lines_ok       = 0;
static uint32_t    s_lines_err      = 0;
static uint32_t    s_crc32_app      = 0xFFFFFFFFUL;
static bool        s_erased         = false;   /* стирание секторов уже выполнено */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void     boot_send(const char *s);
static void     boot_printf(const char *fmt, ...);
static void     boot_send_hex32(uint32_t v);
static void     boot_process_line(const char *line, size_t len);
static void     boot_reset_line(void);
static void     boot_idle_loop(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* ---------- Отправка строки в UART2 (блокирующая, короткая) ------------- */
/* ---------- Печать статуса (замена Hex_StatusToString) ------------------- */
static const char *hex_status_str(HexStatus_t st)
{
    switch (st) {
        case HEX_OK:              return "OK";
        case HEX_ERR_FORMAT:      return "ERR_FORMAT";
        case HEX_ERR_LENGTH:      return "ERR_LENGTH";
        case HEX_ERR_CHECKSUM:    return "ERR_CHECKSUM";
        case HEX_ERR_HEXCHAR:     return "ERR_HEXCHAR";
        case HEX_ERR_TYPE:        return "ERR_TYPE";
        case HEX_ERR_UNSUPPORTED: return "ERR_UNSUPPORTED";
        case HEX_EOF:             return "EOF";
        case HEX_BUFFER_FULL:     return "BUFFER_FULL";
        default:                  return "UNKNOWN";
    }
}
static void boot_send(const char *s)
{
    size_t len = strlen(s);
    HAL_UART_Transmit(&huart2, (const uint8_t *)s, (uint16_t)len, 200);
}

/* ---------- Мини-printf (без newlib printf — экономия Flash) ------------- */
static void boot_printf(const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        HAL_UART_Transmit(&huart2, (const uint8_t *)buf,
                          (uint16_t)((n < (int)sizeof(buf)) ? n : (int)sizeof(buf)-1),
                          200);
    }
}

/* ---------- Печать 32-битного числа в hex --------------------------------- */
static void boot_send_hex32(uint32_t v)
{
    char b[11];
    const char *hex = "0123456789ABCDEF";
    b[0] = '0'; b[1] = 'x';
    for (int i = 0; i < 8; i++) {
        b[2 + i] = hex[(v >> ((7 - i) * 4)) & 0xFu];
    }
    b[10] = '\0';
    boot_send(b);
}

static const char *reset_kind_str(ResetKind_t k)
{
    switch (k) {
        case RESET_KIND_POWER_ON: return "POWER_ON";
        case RESET_KIND_PIN:      return "PIN(NRST)";
        case RESET_KIND_SOFTWARE: return "SOFTWARE";
        case RESET_KIND_IWDG:     return "IWDG";
        case RESET_KIND_WWDG:     return "WWDG";
        case RESET_KIND_LOW_POWER:return "LOW_POWER";
        case RESET_KIND_BOR:      return "BOR";
        default:                  return "UNKNOWN";
    }
}

static void boot_print_reset_log(void)   /* ← убрать аргумент, оставить глобальную */
{
    ResetRecord_t last;
    bool have = ResetCause_ReadLast(&last);

    boot_send("--- Reset log ---\r\n");
    boot_printf("boot_count  : %lu\r\n", (unsigned long)ResetCause_GetBootCount());
    boot_printf("reset_flags : 0x%04X\r\n", (unsigned)ResetCause_GetFlags());
    boot_printf("reset_kind  : %s\r\n",  reset_kind_str(ResetCause_GetKind()));
    boot_printf("save_flash  : %s\r\n",  s_log_saved_ok ? "ok" : "FAILED");   /* ← ДИАГНОСТИКА */
    boot_printf("read_last   : %s\r\n",  have ? "found" : "none");           /* ← ДИАГНОСТИКА */
    if (have) {
        boot_printf("last tick_ms: %lu\r\n", (unsigned long)last.tick_ms);
        boot_printf("last boot   : %lu\r\n", (unsigned long)last.boot_count);
        boot_printf("last magic  : 0x%08lX\r\n", (unsigned long)last.magic); /* ← ДИАГНОСТИКА */
    }

/* ===== ДИАГНОСТИКА: вставить ЗДЕСЬ, перед закрывающей скобкой ===== */
  /*      boot_printf("DBG slot    : %lu\r\n",       (unsigned long)Dbg_Slot);
        boot_printf("DBG addr    : 0x%08lX\r\n",   (unsigned long)Dbg_Addr);
        boot_printf("DBG magic W : 0x%08lX\r\n",   (unsigned long)Dbg_MagicWritten);
        boot_printf("DBG magic R : 0x%08lX\r\n",   (unsigned long)Dbg_MagicReadBack);
        boot_printf("DBG magic M : 0x%08lX\r\n",   (unsigned long)Dbg_MagicViaMemcpy);
        boot_printf("DBG free2   : %lu\r\n",       (unsigned long)Dbg_FreeSlotAfter);
        boot_printf("DBG RL[0]   : 0x%08lX\r\n",   (unsigned long)Dbg_ReadLastIter1);
        boot_printf("DBG RL[1]   : 0x%08lX\r\n",   (unsigned long)Dbg_ReadLastIter2);
        */
/* ======================= КОНЕЦ ДИАГНОСТИКИ ======================= */
    boot_send("-----------------\r\n");
}

/* ---------- Сброс накопителя строки --------------------------------------- */
static void boot_reset_line(void)
{
    s_line_len = 0;
    s_line_buf[0] = '\0';
}

/* ---------- Главный обработчик строки ------------------------------------- */
static void boot_process_line(const char *line, size_t len)
{
    if (len == 0) { return; }

    /* Обрезаем CR/LF и ведущие пробелы */
    while (len && (line[len - 1] == '\r' || line[len - 1] == '\n' ||
                   line[len - 1] == ' ' || line[len - 1] == '\t')) {
        len--;
    }
    while (len && (*line == ' ' || *line == '\t')) { line++; len--; }
    if (len == 0) { return; }

    /* Принимаем только строки Intel HEX */
    if (line[0] != ':') {
        boot_printf("SKIP non-HEX: %.*s\r\n", (int)(len > 20 ? 20 : len), line);
        s_lines_err++;
        BootLed_EventError(); /* красный */
        return;
    }

    HexRecord_t rec;
    HexStatus_t st = Hex_ParseLine(line, len, &rec);

    if (st != HEX_OK && st != HEX_EOF) {
        s_lines_err++;
        boot_printf("ERR line %u: %s\r\n", (unsigned)s_lines_err, hex_status_str(st));
        BootLed_EventError(); /* красный */
        return;
    }

    /* Привязать абсолютный адрес (тип 04/05) */
    if (Hex_ApplyRecord(&rec, &s_upper) != 0) {
        boot_printf("ERR line %u: apply failed\r\n", (unsigned)s_lines_err);
        s_lines_err++;
        BootLed_EventError(); /* красный */
        return;
    }
    s_lines_ok++;

    /* -------- Тип 00 — данные: пишем во Flash -------- */
    if (rec.type == 0x00) {
        uint32_t addr = rec.address;              /* УЖЕ абсолютный */

        if (addr < FLASH_APP_BEGIN || addr >= FLASH_APP_END) {
            boot_send("ERR data address out of range\r\n");
            s_lines_err++;
            BootLed_EventError(); /* красный */
            return;
        }

        /* Первая запись — стереть сектора приложения */
        if (!s_erased) {
            boot_send("Erasing sectors 2..9...\r\n");
            BootLed_EventFlash();
            if (Flash_EraseRange(2, 3) != FLASH_DRV_OK ||
                Flash_EraseRange(4, 9) != FLASH_DRV_OK) {
                boot_send("ERR erase\r\n");
                BootLed_EventError();
                s_lines_err++;
                return;
             }
             /* очистка мусора, накопленного во время стирания */
             __HAL_UART_CLEAR_OREFLAG(&huart2);
             while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE)) {
                 (void)huart2.Instance->DR;
             }
             boot_send("OK erase done\r\n");
             s_erased = true;
             s_state = BOOT_PROGRAMMING;
          }

        uint8_t tmp[32];
        size_t ll = rec.length;
        if (ll > sizeof(tmp)) {
            boot_send("ERR data chunk too long\r\n");
            s_lines_err++;
            return;
        }
        memcpy(tmp, rec.data, ll);
        size_t padded = (ll + 3u) & ~3u;
        while (ll < padded) { tmp[ll++] = 0xFFu; }

        if (Flash_WriteBuffer(addr, tmp, (uint32_t)padded) != FLASH_DRV_OK) {
            boot_send("ERR write\r\n");
            BootLed_EventError(); /* красный */
            s_lines_err++;
            return;
        }
        if (Flash_Verify(addr, tmp, (uint32_t)padded) != FLASH_DRV_OK) {
            boot_send("ERR verify\r\n");
            BootLed_EventError(); /* красный */
            s_lines_err++;
            return;
        }
        s_bytes_written += (uint32_t)rec.length;
        s_crc32_app = Hex_CRC32(rec.data, rec.length, s_crc32_app);

        boot_printf("OK  %u bytes @ ", (unsigned)rec.length);
        boot_send_hex32(addr);
        boot_send("\r\n");

        // BootLed_EventOk();           /* оранжевый: 40 мс */
        /* оставляем только короткий индикатор на каждые 32 строки: */
     //   if ((s_lines_ok & 0x1F) == 0) {
           //   HAL_GPIO_TogglePin(GPIOD, BOOT_LED_ORANGE_PIN);
       //  }
    }
    /* -------- Тип 01 — EOF -------- */
    else if (rec.type == 0x01) {
        s_crc32_app ^= 0xFFFFFFFFUL;
        boot_send("EOF received.\r\n");
        boot_printf("CRC32 of application: 0x%08lX\r\n", (unsigned long)s_crc32_app);
        BootLed_EventEof();          /* синий: 3 вспышки */
        s_state = BOOT_DONE;
    }
    /* -------- Тип 04 — верхний адрес -------- */
    else if (rec.type == 0x04) {
        boot_send("OK  ext linear address set\r\n");
    }
    /* -------- Тип 05 — стартовый адрес -------- */
    else if (rec.type == 0x05) {
        boot_send("OK  start address (ignored)\r\n");
    }
}

/* ---------- Ожидание команды / чтения HEX-строк ---------------------------- */
static void boot_idle_loop(void)
{
	static bool s_banner_done = false;
	uint8_t ch;
    uint32_t t_start = HAL_GetTick();
    if (s_state != BOOT_DONE && s_state != BOOT_PROGRAMMING) {
            s_state = BOOT_WAIT_CMDLINE;
        }

    BootLed_OnReady();               /* перестраховка: зелёный ON */

    if (!s_banner_done) {
    	s_banner_done = true;
    	boot_send("\r\n=== STM32F4 Bootloader v1.0 ===\r\n");
    	/* Отправить Intel HEX с окончаниями строк CR/LF */
    	boot_send("Send Intel HEX with CR/LF line endings.\r\n");
    	/* Ожидание данных. */
    	boot_send("Waiting for data...\r\n");

    	boot_print_reset_log();          /* журнал в терминал */
    }

    while (s_state != BOOT_DONE)
    {
        /* Таймаут только если приложение валидно */
        if (!hold_boot && (s_state == BOOT_WAIT_CMDLINE) && AppJump_IsValid() &&
            (HAL_GetTick() - t_start > BOOT_START_TIMEOUT_MS)) {
            break;
        }

        /* HAL_ERROR часто = ORE (переполнение RX). Без сброса приём
           залипает навсегда. Чистим флаг и продолжаем. */
        if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_ORE)) {
             	 __HAL_UART_CLEAR_OREFLAG(&huart2);
         }
         if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_FE | UART_FLAG_NE)) {
                 __HAL_UART_CLEAR_FLAG(&huart2, UART_FLAG_FE | UART_FLAG_NE);
         }
        if (HAL_UART_Receive(&huart2, &ch, 1, 50) != HAL_OK) {
            continue;
        }

        if (ch == '\n') {
            s_line_buf[s_line_len] = '\0';
            boot_process_line(s_line_buf, s_line_len);
            boot_reset_line();
            if (s_lines_ok + s_lines_err >= BOOT_MAX_LINES) {
                boot_send("ERR too many lines\r\n");
                break;
            }
        } else if (ch == '\r') {
            /* пропускаем */
        } else {
            if (s_line_len < sizeof(s_line_buf) - 1) {
                s_line_buf[s_line_len++] = (char)ch;
            } else {
                boot_send("ERR line too long\r\n");
                boot_reset_line();
                s_lines_err++;
            }
        }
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

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  /* 1. Считываем и очищаем причину сброса сразу после тактирования. */
      ResetCause_Detect(NULL);

      /* 2. Логируем факт сброса в Sector 11 (необязательно, но полезно). */
      s_log_saved_ok = ResetCause_SaveToFlash();

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  BootLed_Init();                     /* зажигаем зелёный светодиод = «я в загрузчике» */

  /* 3. Решаем: приложение валидно? Прыгаем сразу в него?                 */
  /* --- антидребезг B1: 6 чтений с интервалом 10 мс = 60 мс окно --- */
  bool b1_ok = true;
  for (int i = 0; i < 6; i++)
  {
      if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) != GPIO_PIN_SET)
      {
    	  b1_ok = false; break;
      }
      HAL_Delay(10);
  }
      /*    Кнопка PA0 (B1_USER): зажать при сбросе → остаться в загрузчике.    */
      bool stay_in_boot = b1_ok;
      hold_boot = stay_in_boot;      /* ← защёлка: держимся до следующего RESET */

      if (!stay_in_boot && AppJump_IsValid()) {
          boot_send("\r\nValid app found, jumping to 0x08008000...\r\n");
          HAL_Delay(50);
          BootLed_AllOff();               /* отдаём LED приложению */
          AppJump_ToApplication();
      }

      /* 4. Остаёмся в загрузчике — принимаем HEX и шьём приложение.          */
      s_erased = false;        /* новая сессия — стирать один раз */
      boot_idle_loop();

      /* 5. Передача завершена (EOF), приложение валидно? Прыгаем. */
            if (s_state == BOOT_DONE && AppJump_IsValid()) {
                boot_send("Programming done. Jumping...\r\n");
                HAL_Delay(50);
                BootLed_AllOff();
                AppJump_ToApplication();
            }

            /* App невалиден — остаёмся в загрузчике, БЕЗ сброса. */
            boot_send("No valid application at 0x08008000.\r\n");
            boot_send("Staying in bootloader. Send HEX again.\r\n");
            BootLed_OnReady();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	  //s_erased = false;
	  boot_idle_loop();
	  if (s_state == BOOT_DONE) break;   /* выйти и прыгнуть/остаться */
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
