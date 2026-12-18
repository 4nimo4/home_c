/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Демонстрация AES-256 (режим ECB) на STM32F407VG,
  *                   плата STM32F4-DISCOVERY.
  *
  *  Краткое описание
  *  ----------------
  *  Программа проверяет работу предкомпилированной криптобиблиотеки
  *  X-CUBE-CRYPTO V3.0.0 (libSTM32CryptographicV3.0.0_CM4_GCC_ot.a).
  *  Сначала 64 байта тестового вектора NIST SP 800-38A шифруются
  *  AES-256-ECB ключом из 32 байт и результат побайтово сравнивается
  *  с эталонным шифротекстом. Затем эталонный шифротекст расшифровывается
  *  и сравнивается с исходным открытым текстом.
  *
  *  Индикация результата:
  *    LD4 (PD12, зелёный)  — мигает 6 раз и остаётся ГОРЕТЬ: тест пройден;
  *    LD5 (PD14, красный)  — мигает: ошибка шифрования или несовпадение.
  *
  *  Важные моменты
  *  --------------
  *   1. Обязателен вызов __CRC_CLK_ENABLE(): библиотека использует
  *      аппаратный блок CRC для внутренней проверки контекста.
  *   2. Архив собран с soft-float ABI, поэтому проект переведён
  *      на -mfloat-abi=softfp (иначе ошибка линковки VFP-регистров).
  *   3. Для режима ECB длина данных должна быть кратна 16 байтам.
  *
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
#include "i2c.h"
#include "i2s.h"
#include "spi.h"
#include "usb_host.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* Главный заголовок X-CUBE-CRYPTO: объявляет функции AES_ECB_*,
 * структуру AESECBctx_stt, константы AES_SUCCESS, E_SK_DEFAULT,
 * CRL_AES256_KEY и т.д. */
#include "crypto.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* Результат сравнения двух буферов, как в примерах ST:
 * FAILED = 0, PASSED = 1. Используется для явного указания
 * в коде, что мы проверяем буферы, а не просто получаем bool. */
typedef enum {FAILED = 0, PASSED = !FAILED} TestStatus;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* Длина тестового сообщения: 64 байта = 4 блока AES по 16 байт.
 * В режиме ECB длина ОБЯЗАТЕЛЬНО должна быть кратна 16,
 * иначе Append/Finish вернут AES_ERR_BAD_INPUT_SIZE. */
#define PLAINTEXT_LENGTH 64
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* ---------------------------------------------------------------------------
 * ТЕСТОВЫЙ ВЕКТОР NIST SP 800-38A, приложение F, AES-256, ECB, блоки 1..4
 * -------------------------------------------------------------------------*/
/* Исходные (открытые) данные — 4 блока по 16 байт. const => лежат во Flash,
 * занимают RAM только при обращении через указатель. */
const uint8_t Plaintext[PLAINTEXT_LENGTH] =
  {
    0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
    0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a,
    0xae, 0x2d, 0x8a, 0x57, 0x1e, 0x03, 0xac, 0x9c,
    0x9e, 0xb7, 0x6f, 0xac, 0x45, 0xaf, 0x8e, 0x51,
    0x30, 0xc8, 0x1c, 0x46, 0xa3, 0x5c, 0xe4, 0x11,
    0xe5, 0xfb, 0xc1, 0x19, 0x1a, 0x0a, 0x52, 0xef,
    0xf6, 0x9f, 0x24, 0x45, 0xdf, 0x4f, 0x9b, 0x17,
    0xad, 0x2b, 0x41, 0x7b, 0xe6, 0x6c, 0x37, 0x10
  };

/* Key to be used for AES encryption/decryption */
/* Ключ AES-256 — 32 байта (CRL_AES256_KEY == 32, определено в crypto.h).
 * Не const специально: некоторые версии API ожидают uint8_t* без const
 * (в реальном проекте ключ тоже лучше держать в защищённой области). */
uint8_t Key[CRL_AES256_KEY] =
  {
    0x60, 0x3d, 0xeb, 0x10, 0x15, 0xca, 0x71, 0xbe,
    0x2b, 0x73, 0xae, 0xf0, 0x85, 0x7d, 0x77, 0x81,
    0x1f, 0x35, 0x2c, 0x07, 0x3b, 0x61, 0x08, 0xd7,
    0x2d, 0x98, 0x10, 0xa3, 0x09, 0x14, 0xdf, 0xf4,
  };

/* Buffer to store the output data */
/* Выходной буфер, используется ДВАЖДЫ (экономия RAM):
 *   1) после Encrypt  — здесь лежит ШИФРОТЕКСТ;
 *   2) после Decrypt  — здесь лежит РАСШИФРОВАННЫЙ текст.
 * Так можно делать, потому что после сверки шифротекст больше не нужен.
 * >>> Именно этот массив нужен на снимке экрана отладки. */
uint8_t OutputMessage[PLAINTEXT_LENGTH];

/* Size of the output data */
/* Фактическая длина данных в OutputMessage, возвращённая библиотекой.
 * Для ECB без паддинга после Finish должна оставаться равной 64. */
uint32_t OutputMessageLength = 0;

/* Эталонный шифротекст NIST — то, что ДОЛЖНО получиться при шифровании
 * Plaintext ключом Key. const => хранится во Flash. */
const uint8_t Expected_Ciphertext[PLAINTEXT_LENGTH] =
  {
    0xf3, 0xee, 0xd1, 0xbd, 0xb5, 0xd2, 0xa0, 0x3c,
    0x06, 0x4b, 0x5a, 0x7e, 0x3d, 0xb1, 0x81, 0xf8,
    0x59, 0x1c, 0xcb, 0x10, 0xd4, 0x10, 0xed, 0x26,
    0xdc, 0x5b, 0xa7, 0x4a, 0x31, 0x36, 0x28, 0x70,
    0xb6, 0xed, 0x21, 0xb9, 0x9c, 0xa6, 0xf4, 0xf9,
    0xf1, 0x53, 0xe7, 0xb1, 0xbe, 0xaf, 0xed, 0x1d,
    0x23, 0x30, 0x4b, 0x7a, 0x39, 0xf9, 0xf3, 0xff,
    0x06, 0x7d, 0x8d, 0x8f, 0x9e, 0x24, 0xec, 0xc7
  };
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void MX_USB_HOST_Process(void);

/* USER CODE BEGIN PFP */
/* Обёртки над низкоуровневым API библиотеки. Прототипы нужны,
 * потому что определения находятся ниже main(). */
int32_t STM32_AES_ECB_Encrypt(uint8_t* InputMessage,
                              uint32_t InputMessageLength,
                              uint8_t  *AES256_Key,
                              uint8_t  *OutputMessage,
                              uint32_t *OutputMessageLength);

int32_t STM32_AES_ECB_Decrypt(uint8_t* InputMessage,
                              uint32_t InputMessageLength,
                              uint8_t *AES256_Key,
                              uint8_t  *OutputMessage,
                              uint32_t *OutputMessageLength);
/* Побайтовое сравнение двух буферов. */
TestStatus Buffercmp(const uint8_t* pBuffer,
                     uint8_t* pBuffer1,
                     uint16_t BufferLength);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/**
  * @brief  Шифрование AES-256 в режиме ECB (обёртка над X-CUBE-CRYPTO).
  *
  * Идея API библиотеки — трёхшаговая схема:
  *     Init   -> загрузка ключа и подготовка контекста;
  *     Append -> шифрование полных блоков (здесь 64 байта = 4 блока);
  *     Finish -> обработка «хвоста»; для ECB без паддинга хвост = 0 байт.
  * Append можно вызывать несколько раз подряд — это позволяет шифровать
  * данные потоком, дописывая результат по смещению *OutputMessageLength.
  *
  * Контекст AESctx выделяется НА СТЕКЕ: библиотека не использует
  * динамическую память (malloc), что важно для микроконтроллера.
  *
  * @param  InputMessage        указатель на шифруемые данные
  * @param  InputMessageLength  длина в байтах (кратна 16)
  * @param  AES256_Key          указатель на 32-байтный ключ
  * @param  OutputMessage       буфер для шифротекста
  * @param  OutputMessageLength сюда пишется фактическая длина результата
  * @retval AES_SUCCESS либо код ошибки:
  *         AES_ERR_BAD_INPUT_SIZE, AES_ERR_BAD_OPERATION,
  *         AES_ERR_BAD_CONTEXT, AES_ERR_BAD_PARAMETER
  */
int32_t STM32_AES_ECB_Encrypt(uint8_t* InputMessage,
                              uint32_t InputMessageLength,
                              uint8_t  *AES256_Key,
                              uint8_t  *OutputMessage,
                              uint32_t *OutputMessageLength)
{
  AESECBctx_stt AESctx;						/* контекст операции на стеке */

  uint32_t error_status = AES_SUCCESS;

  int32_t outputLength = 0; /* сколько байт записала ОДНА операция */

  /* Set flag field to default value */
  /* mFlags — набор флагов режима. E_SK_DEFAULT = обычный режим
       * (не SChannels — без аппаратной защиты от side-channel-атак). */
  AESctx.mFlags = E_SK_DEFAULT;

  /* Set key size to 32 (corresponding to AES-256) */
  /* mKeySize — размер ключа В БАЙТАХ: 16 = AES-128, 24 = AES-192,
     * 32 = AES-256 */
  AESctx.mKeySize = 32;

  /* Initialize the operation, by passing the key.
   * Third parameter is NULL because ECB doesn't use any IV */
  /* Init: третий параметр NULL — режим ECB не использует вектор
     * инициализации (IV). Если бы был CBC, здесь передавался бы IV. */
  error_status = AES_ECB_Encrypt_Init(&AESctx, AES256_Key, NULL );

  /* check for initialization errors */
  /* Append: шифруем все полные блоки. 64 байта -> 64 байта на выходе. */
  if (error_status == AES_SUCCESS)
  {
    /* Encrypt Data */
    error_status = AES_ECB_Encrypt_Append(&AESctx,
                                          InputMessage,
                                          InputMessageLength,
                                          OutputMessage,
                                          &outputLength);

    if (error_status == AES_SUCCESS)
    {
      /* Write the number of data written*/
    	/* Запоминаем длину уже обработанного результата... */
      *OutputMessageLength = outputLength;
      /* Do the Finalization */
      /* ...и просим Finish дописать остаток СРАЗУ за ним.
            * Для ECB и длины, кратной 16, outputLength из Finish = 0. */
      error_status = AES_ECB_Encrypt_Finish(&AESctx,
    		  OutputMessage + *OutputMessageLength, &outputLength);
      /* Add data written to the information to be returned */
      /* Суммируем обе порции — итоговая длина в выходном буфере. */
      *OutputMessageLength += outputLength;
    }
  }

  return error_status;
}


/**
  * @brief  Дешифрование AES-256 в режиме ECB (обёртка над X-CUBE-CRYPTO).
  *
  * Полностью зеркальна STM32_AES_ECB_Encrypt(), только вызывает
  * AES_ECB_Decrypt_Init / Append / Finish.
  *
  * @param  InputMessage        шифротекст
  * @param  InputMessageLength  длина в байтах (кратна 16)
  * @param  AES256_Key          32-байтный ключ
  * @param  OutputMessage       буфер для открытого текста
  * @param  OutputMessageLength итоговая длина результата
  * @retval AES_SUCCESS либо код ошибки
  */
int32_t STM32_AES_ECB_Decrypt(uint8_t* InputMessage,
                              uint32_t InputMessageLength,
                              uint8_t  *AES256_Key,
                              uint8_t  *OutputMessage,
                              uint32_t *OutputMessageLength)
{
  AESECBctx_stt AESctx;

  uint32_t error_status = AES_SUCCESS;

  int32_t outputLength = 0;

  /* Set flag field to default value */
  AESctx.mFlags = E_SK_DEFAULT;

  /* Set key size to 32 (corresponding to AES-256) */
  AESctx.mKeySize = 32; 			/* AES-256, в байтах */

  /* Initialize the operation, by passing the key.
   * Third parameter is NULL because ECB doesn't use any IV */
  /* Для ECB IV не нужен -> NULL */
  error_status = AES_ECB_Decrypt_Init(&AESctx, AES256_Key, NULL );

  /* check for initialization errors */
  if (error_status == AES_SUCCESS)
  {
    /* Decrypt Data */
    error_status = AES_ECB_Decrypt_Append(&AESctx,
                                          InputMessage,
                                          InputMessageLength,
                                          OutputMessage,
                                          &outputLength);

    if (error_status == AES_SUCCESS)
    {
      /* Write the number of data written*/
      *OutputMessageLength = outputLength;
      /* Do the Finalization */
      error_status = AES_ECB_Decrypt_Finish(&AESctx, OutputMessage + *OutputMessageLength, &outputLength);
      /* Add data written to the information to be returned */
      *OutputMessageLength += outputLength;
    }
  }

  return error_status;
}

/**
  * @brief  Побайтовое сравнение двух буферов.
  * @param  pBuffer, pBuffer1  сравниваемые буферы
  * @param  BufferLength       количество байт для сравнения
  * @retval PASSED — содержимое идентично, FAILED — есть расхождение
  */
TestStatus Buffercmp(const uint8_t* pBuffer, uint8_t* pBuffer1, uint16_t BufferLength)
{
  while (BufferLength--)
  {
    if (*pBuffer != *pBuffer1)
    {
      return FAILED;  /* выходим на первом же несовпадении */
    }

    pBuffer++;
    pBuffer1++;
  }

  return PASSED;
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
  /* RCC: HSE 8 МГц -> PLL -> SYSCLK = 168 МГц,
     * AHB = 168 МГц, APB1 = 42 МГц, APB2 = 84 МГц. */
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
  MX_USB_HOST_Init();
  /* USER CODE BEGIN 2 */
  /* =====================================================================
     * ПРИКЛАДНАЯ ЧАСТЬ: самопроверка AES-256 ECB по векторам NIST
     * =====================================================================*/
  int32_t status;		/* код возврата библиотеки (AES_SUCCESS == 0)  */
  uint32_t st;			/* 1 = шифротекст совпал с эталоном, 0 = нет    */

  /* Гасим оба светодиода на старте, чтобы состояние было предсказуемым. */
  HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);

  /* ОБЯЗАТЕЛЬНО: библиотека X-CUBE-CRYPTO (_ot-сборка) использует блок CRC
     * контроллера для внутренней проверки целостности контекста.
     * Без этой строки AES_ECB_*_Init вернёт ошибку, и на плате
     * будет мигать красный LD5. Проверено на железе. */
  __CRC_CLK_ENABLE();

  /* ---- Шаг 1. ШИФРОВАНИЕ ---------------------------------------------
     * Plaintext (64 байта, открытый текст) + Key (32 байта) =>
     * OutputMessage (64 байта шифротекста).
     * >>> Удобная точка для breakpoint: ПОСЛЕ этой строки в OutputMessage
     *     лежит зашифрованный массив. */
   status = STM32_AES_ECB_Encrypt((uint8_t*)Plaintext, PLAINTEXT_LENGTH, Key,
                                  OutputMessage, &OutputMessageLength);
   /* ---- Шаг 2. СВЕРКА С ЭТАЛОНОМ --------------------------------------
      * st = 1 только если библиотека отработала без ошибки И шифротекст
      * побайтово совпал с Expected_Ciphertext из NIST SP 800-38A. */
   st = (status == AES_SUCCESS &&
         Buffercmp(Expected_Ciphertext, OutputMessage, PLAINTEXT_LENGTH) == PASSED) ? 1 : 0;

   /* Сбрасываем счётчик длины перед дешифрованием (Decrypt всё равно
      * перезапишет его, но так код читается однозначно). */
   OutputMessageLength = 0;

   /* ---- Шаг 3. ДЕШИФРОВАНИЕ -------------------------------------------
      * Берём ЭТАЛОННЫЙ шифротекст и получаем обратно открытый текст
      * всё в тот же буфер OutputMessage (старое содержимое уже не нужно). */
   status = STM32_AES_ECB_Decrypt((uint8_t*)Expected_Ciphertext, PLAINTEXT_LENGTH, Key,
                                  OutputMessage, &OutputMessageLength);
   /* ---- Шаг 4. ИТОГОВАЯ ПРОВЕРКА И ИНДИКАЦИЯ --------------------------
      * Тест считается пройденным при ВЫПОЛНЕНИИ ВСЕХ четырёх условий:
      *   1) второй вызов API вернул AES_SUCCESS;
      *   2) расшифрованное совпало с исходным Plaintext;
      *   3) зашифрованное ранее совпало с эталоном (st == 1);
      *   4) длина результата ровно 64 байта. */
   if (status == AES_SUCCESS &&
       Buffercmp(Plaintext, OutputMessage, PLAINTEXT_LENGTH) == PASSED && st
	   	   	   && (OutputMessageLength == PLAINTEXT_LENGTH))
   {
	   /* УСПЕХ: LD4 мигает 6 переключений (3 «мигания» с паузой 200 мс),
	        * затем остаётся ГОРЕТЬ зелёным. */
	   for (int i = 0; i < 6; i++)
	   {
		   HAL_GPIO_TogglePin(LD4_GPIO_Port, LD4_Pin); HAL_Delay(200);
	   }
	    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);   /* зелёный: успех */
   }
   else
   {
	   /* ОШИБКА: бесконечное мигание LD5 (красный) с периодом 500 мс.
	        * Заходим сюда, если AES вернул ошибку или данные не совпали. */
	   while (1)
     {
       HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);              /* красный: ошибка */
       HAL_Delay(250);
     }
   }
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
   /* Основной цикл. К AES-тесту отношения не имеет: тест выполняется
      * ОДИН РАЗ до входа в цикл. Цикл нужен только для USB Host,
      * который сгенерировал CubeMX. */
  while (1)
  {
    /* USER CODE END WHILE */
    MX_USB_HOST_Process();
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
  //__disable_irq();
	/* Бесконечное мигание LD5 — визуальный признак сбоя инициализации
	   * (например, не запустился кварц HSE 8 МГц). Задержка сделана
	   * программным циклом, т.к. SysTick может быть недоступен. */
  while (1)
  {
	  HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
	  for (volatile uint32_t i = 0; i < 800000; i++)
	  {
		  __NOP();
	  }
	  HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);
	  for (volatile uint32_t i = 0; i < 800000; i++)
	  {
		  __NOP();
	  }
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
