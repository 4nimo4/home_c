/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    rtc.c
  *
  *   Вся информационная диагностика инициализации RTC (DR1/ISR/INITS,
  *   сообщения о сбросе backup-домена, запуске LSI, установке времени,
  *   промежуточные ISR-снимки и т.п.) переведена с UART_SendString/Fmt
  *   на UART_DiagString/Fmt — видна только при DIAG ON.
  *
  *   Критические сообщения об ОШИБКАХ (SetTime/SetDate FAILED,
  *   таймауты LSI/INITS/WaitForSynchro — пути, ведущие к Error_Handler())
  *   остаются БЕЗУСЛОВНО видимыми (UART_SendString/Fmt), т.к. они нужны
  *   для диагностики сбоя независимо от режима DIAG.
  *
  *   Итоговую сводку по RTC теперь печатает main.c одним компактным
  *   блоком BOOT REPORT после MX_RTC_Init().
  *
  * Маркеры в DR1:
  *   0xBEEF       — обычный warm boot (backup domain не сбрасывался)
  *   0x57ADB100   — пробуждение из STANDBY (записывает power_modes.c)
  ******************************************************************************
  */
/* USER CODE END Header */

#include "rtc.h"

/* USER CODE BEGIN 0 */
#include "uart_log.h"

#define STANDBY_MARKER   0x57ADB100U
#define DOMAIN_OK_MARKER 0xBEEFU

/*
 * Флаг, выставляемый ДО HAL_RTC_Init — чтобы пропустить SetTime.
 * Нужен потому, что после HAL_RTC_Init бит RTC_ISR_INITS
 * может вести себя непредсказуемо и не годится как критерий
 * "уже было установлено время" — поэтому запоминаем решение заранее.
 */
static uint32_t g_rtc_skip_settime = 0U;

/* USER CODE END 0 */

RTC_HandleTypeDef hrtc;

void MX_RTC_Init(void)
{
    /* USER CODE BEGIN RTC_Init 0 */

    /* 1. Включаем PWR и открываем backup-домен */
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();

    /*
     * 2. Читаем маркеры ДО HAL_RTC_Init / ДО любого сброса домена.
     *    После STANDBY backup-домен не сбрасывался, поэтому DR1 и DR6..DR10
     *    содержат данные, записанные перед входом в STANDBY.
     */
    uint32_t already_reset  = 0U;
    g_rtc_skip_settime      = 0U;

    /*
     * Проверяем, что backup-домен уже был настроен ранее:
     * RTCEN=1 и RTCSEL != 0 означают, что RTC уже тактируется
     * и домен не сброшен (т.е. это НЕ первое включение после
     * полного обесточивания платы / ручного сброса backup-домена).
     */
    if ((RCC->BDCR & RCC_BDCR_RTCEN) && (RCC->BDCR & (3U << 8)))
    {
        /* Прямое чтение backup-регистра DR1 через адрес, минуя HAL,
         * т.к. HAL_RTCEx_BKUPRead доступен только после HAL_RTC_Init,
         * а нам нужно узнать маркер ДО инициализации. */
        volatile uint32_t *bkp1 =
            (volatile uint32_t *)(RTC_BASE + 0x50U + 4U);

        uint32_t marker = *bkp1;
        uint32_t inits  = (RTC->ISR & RTC_ISR_INITS) ? 1U : 0U;

        UART_DiagFmt("RTC: DR1=0x%08lX, ISR=0x%08lX, INITS=%lu\r\n",
                     (unsigned long)marker,
                     (unsigned long)RTC->ISR,
                     (unsigned long)inits);

        /*
         * RTC clock source and backup-domain already exist:
         * domain must NOT be reset, otherwise DR6/DR9 and STANDBY marker
         * will be destroyed.
         */
        already_reset = 1U;

        if (inits != 0U)
        {
            /*
             * Calendar is really running: preserve current time/date.
             * Это и есть случай warm boot / возврата из STANDBY —
             * время RTC идёт непрерывно, перезаписывать его нельзя.
             */
            g_rtc_skip_settime = 1U;
            UART_DiagString("RTC: running calendar -> preserve time/date\r\n");
        }
        else
        {
            /*
             * Backup domain is alive, but calendar initialization was not
             * completed. Keep backup registers, but initialize calendar.
             * (Редкий случай: домен настроен, но календарь ни разу
             * не был корректно проинициализирован.)
             */
            g_rtc_skip_settime = 0U;
            UART_DiagString("RTC: backup domain alive, but INITS=0 -> "
                            "initialize calendar without backup reset\r\n");
        }
    }
    else
    {
        /* Первое включение платы «с нуля» либо backup-домен
         * был сброшен ранее (например, батарейка/VBAT отсутствовал). */
        UART_DiagString("RTC: RTCEN=0 or RTCSEL=0 -> first start\r\n");
    }

    /* 3. Сброс backup-домена только при первом старте.
     *    Если already_reset=1 — пропускаем весь блок ниже,
     *    чтобы не потерять backup-регистры и маркеры. */
    if (!already_reset)
    {
        UART_DiagString("RTC: first start -> backup domain RESET for clean LSI lock\r\n");

        /* Полный сброс backup-домена нужен для гарантированно
         * чистого старта LSI и консистентного состояния RTC/BDCR. */
        __HAL_RCC_BACKUPRESET_FORCE();
        for (volatile uint32_t i = 0; i < 10000U; i++) { (void)i; }
        __HAL_RCC_BACKUPRESET_RELEASE();
        for (volatile uint32_t i = 0; i < 10000U; i++) { (void)i; }

        __HAL_RCC_PWR_CLK_ENABLE();
        HAL_PWR_EnableBkUpAccess();

        /* Запустить LSI вручную (а не через MX_RCC) —
         * чтобы контролировать таймаут и иметь возможность
         * выдать диагностику/ошибку именно в контексте RTC. */
        RCC->CSR |= RCC_CSR_LSION;
        uint32_t to = 1000000U;
        while (((RCC->CSR & RCC_CSR_LSIRDY) == 0U) && (--to > 0U)) {}
        if (to == 0U) { UART_SendString("RTC: LSI start TIMEOUT!\r\n"); Error_Handler(); }
        UART_DiagString("RTC: LSI ready\r\n");

        RCC->BDCR |= (2U << 8);        /* RTCSEL = LSI */
        RCC->BDCR |= RCC_BDCR_RTCEN;  /* RTCEN  = 1   */

        UART_DiagFmt("RTC: BDCR=0x%08lX RTCSEL=%lu RTCEN=%lu\r\n",
                     (unsigned long)RCC->BDCR,
                     (unsigned long)((RCC->BDCR >> 8) & 3UL),
                     (unsigned long)((RCC->BDCR >> 15) & 1UL));
    }

    /* USER CODE END RTC_Init 0 */

    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};

    /* USER CODE BEGIN RTC_Init 1 */
    /* USER CODE END RTC_Init 1 */

    hrtc.Instance            = RTC;
    hrtc.Init.HourFormat     = RTC_HOURFORMAT_24;
    hrtc.Init.AsynchPrediv   = 127;
    hrtc.Init.SynchPrediv    = 255;
    hrtc.Init.OutPut         = RTC_OUTPUT_DISABLE;
    hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    hrtc.Init.OutPutType     = RTC_OUTPUT_TYPE_OPENDRAIN;
    if (HAL_RTC_Init(&hrtc) != HAL_OK)
    {
        Error_Handler();
    }

    /* USER CODE BEGIN Check_RTC_BKUP */

    /*
     * После HAL_RTC_Init: INITS может быть 0 или 1.
     * НЕ используем INITS как критерий — используем g_rtc_skip_settime,
     * который был установлен ДО HAL_RTC_Init (см. блок RTC_Init 0).
     */
    UART_DiagFmt("HAL_INIT done: ISR=0x%08lX INITS=%lu RSF=%lu\r\n",
                 (unsigned long)RTC->ISR,
                 (unsigned long)((RTC->ISR & RTC_ISR_INITS) ? 1UL : 0UL),
                 (unsigned long)((RTC->ISR & RTC_ISR_RSF)   ? 1UL : 0UL));

    if (g_rtc_skip_settime)
    {
        /* Время уже идёт (warm boot / выход из STANDBY) —
         * SetTime/SetDate делать НЕЛЬЗЯ, иначе собьём текущее время.
         * Просто дожидаемся синхронизации теневых регистров и
         * уходим сразу к финальному блоку через goto. */
        UART_DiagString("RTC: time preserved (warm/standby boot) -> skip SetTime\r\n");
        HAL_RTC_WaitForSynchro(&hrtc);
        goto rtc_done;
    }

    UART_DiagString("RTC: setting time 00:00:00\r\n");

    /* USER CODE END Check_RTC_BKUP */

    sTime.Hours          = 0x0;
    sTime.Minutes        = 0x0;
    sTime.Seconds        = 0x0;
    sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    sTime.StoreOperation = RTC_STOREOPERATION_RESET;
    if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BCD) != HAL_OK)
    {
        /* Ошибка, ведущая к Error_Handler() — выводится БЕЗУСЛОВНО,
         * независимо от режима DIAG. */
        UART_SendString("RTC: SetTime FAILED\r\n");
        Error_Handler();
    }

    sDate.WeekDay = RTC_WEEKDAY_MONDAY;
    sDate.Month   = RTC_MONTH_JANUARY;
    sDate.Date    = 0x1;
    sDate.Year    = 0x26; /* год 2026 в BCD; главное — НЕ 0x00,
                           иначе RTC_ISR_INITS никогда не установится */
    if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BCD) != HAL_OK)
    {
        UART_SendString("RTC: SetDate FAILED\r\n");
        Error_Handler();
    }

    UART_DiagFmt("RTC: after SetDate ISR=0x%08lX INITS=%lu\r\n",
                 (unsigned long)RTC->ISR,
                 (unsigned long)((RTC->ISR & RTC_ISR_INITS) ? 1UL : 0UL));

    /*
     * INITS не устанавливается сразу после SetDate().
     * Календарю RTC нужен первый «тик»; на LSI это примерно 1 секунда.
     * Ждём установки бита в цикле с жёстким таймаутом 2500 мс —
     * если не дождались, это критическая ошибка (безусловный вывод + Error_Handler).
     */
    uint32_t inits_t0 = HAL_GetTick();

    while ((RTC->ISR & RTC_ISR_INITS) == 0U)
    {
        if ((HAL_GetTick() - inits_t0) >= 2500U)
        {
            UART_SendFmt("RTC: ERROR: INITS timeout, ISR=0x%08lX\r\n",
                         (unsigned long)RTC->ISR);
            Error_Handler();
        }
    }

    UART_DiagString("RTC: INITS=1, calendar is running\r\n");

    if (HAL_RTC_WaitForSynchro(&hrtc) != HAL_OK)
    {
        UART_SendString("RTC: WaitForSynchro FAILED\r\n");
        Error_Handler();
    }

    /* USER CODE BEGIN RTC_Init 2 */
    rtc_done:

    /* Финальный диагностический дамп состояния RTC —
     * сюда попадаем как при обычной инициализации, так и
     * через goto (ветка "время сохранено"). */
    UART_DiagFmt("RTC FINAL: ISR=0x%08lX INITS=%lu RSF=%lu\r\n",
                 (unsigned long)RTC->ISR,
                 (unsigned long)((RTC->ISR & RTC_ISR_INITS) ? 1UL : 0UL),
                 (unsigned long)((RTC->ISR & RTC_ISR_RSF)   ? 1UL : 0UL));

    /* Метка "инициализация RTC прошла", самостоятельного
     * диагностического значения не несёт, но удобна для отладки. */
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0x32F2U);

    /*
     * DR1: если там STANDBY_MARKER — НЕ перезаписываем.
     * main.c прочитает его, обработает wake, и сам запишет 0xBEEF.
     * Это нужно, чтобы между выходом из STANDBY и обработкой
     * этого события в main.c маркер не успел "потеряться"
     * здесь, в MX_RTC_Init().
     */
    uint32_t dr1_cur = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1);
    if (dr1_cur != STANDBY_MARKER)
    {
        HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, DOMAIN_OK_MARKER);
    }

    UART_DiagString("RTC: init OK\r\n");

    /* USER CODE END RTC_Init 2 */
}

/* ====================================================================
 * MspInit
 * ==================================================================== */
void HAL_RTC_MspInit(RTC_HandleTypeDef* rtcHandle)
{
    if (rtcHandle->Instance == RTC)
    {
        /* USER CODE BEGIN RTC_MspInit 0 */
        __HAL_RCC_PWR_CLK_ENABLE();
        HAL_PWR_EnableBkUpAccess();
        /* USER CODE END RTC_MspInit 0 */

        __HAL_RCC_RTC_ENABLE();

        /* USER CODE BEGIN RTC_MspInit 1 */
        /* Разрешаем прерывание RTC Wakeup Timer — именно оно будит
         * MCU из STOP (см. власть над ним в stm32f4xx_it.c:
         * RTC_WKUP_IRQHandler). Без этих двух строк Wakeup Timer
         * тикал бы, но не будил контроллер. */
        HAL_NVIC_SetPriority(RTC_WKUP_IRQn, 0, 0);
        HAL_NVIC_EnableIRQ(RTC_WKUP_IRQn);
        /* USER CODE END RTC_MspInit 1 */
    }
}

void HAL_RTC_MspDeInit(RTC_HandleTypeDef* rtcHandle)
{
    if (rtcHandle->Instance == RTC)
    {
        /* USER CODE BEGIN RTC_MspDeInit 0 */
        /* USER CODE END RTC_MspDeInit 0 */
        __HAL_RCC_RTC_DISABLE();
        /* USER CODE BEGIN RTC_MspDeInit 1 */
        /* USER CODE END RTC_MspDeInit 1 */
    }
}
