/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    stm32f4xx_it.c
  * @brief   Interrupt Service Routines.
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
#include "stm32f4xx_it.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "rtc.h"          /* доступ к hrtc (HAL_RTC_AlarmIRQHandler) */
#include "power_modes.h"  /* g_rtc_wakeup и диагностические счётчики g_irq_* */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN TD */

/* USER CODE END TD */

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
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/* External variables --------------------------------------------------------*/
extern HCD_HandleTypeDef hhcd_USB_OTG_FS;
extern UART_HandleTypeDef huart2;
/* USER CODE BEGIN EV */

/* USER CODE END EV */

/******************************************************************************/
/*           Cortex-M4 Processor Interruption and Exception Handlers          */
/******************************************************************************/
/**
  * @brief This function handles Non maskable interrupt.
  */
void NMI_Handler(void)
{
  /* USER CODE BEGIN NonMaskableInt_IRQn 0 */

  /* USER CODE END NonMaskableInt_IRQn 0 */
  /* USER CODE BEGIN NonMaskableInt_IRQn 1 */
   while (1)
  {
  }
  /* USER CODE END NonMaskableInt_IRQn 1 */
}

/**
  * @brief This function handles Hard fault interrupt.
  */
void HardFault_Handler(void)
{
  /* USER CODE BEGIN HardFault_IRQn 0 */

  /* USER CODE END HardFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_HardFault_IRQn 0 */
    /* USER CODE END W1_HardFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Memory management fault.
  */
void MemManage_Handler(void)
{
  /* USER CODE BEGIN MemoryManagement_IRQn 0 */

  /* USER CODE END MemoryManagement_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_MemoryManagement_IRQn 0 */
    /* USER CODE END W1_MemoryManagement_IRQn 0 */
  }
}

/**
  * @brief This function handles Pre-fetch fault, memory access fault.
  */
void BusFault_Handler(void)
{
  /* USER CODE BEGIN BusFault_IRQn 0 */

  /* USER CODE END BusFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_BusFault_IRQn 0 */
    /* USER CODE END W1_BusFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Undefined instruction or illegal state.
  */
void UsageFault_Handler(void)
{
  /* USER CODE BEGIN UsageFault_IRQn 0 */

  /* USER CODE END UsageFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_UsageFault_IRQn 0 */
    /* USER CODE END W1_UsageFault_IRQn 0 */
  }
}

/**
  * @brief This function handles System service call via SWI instruction.
  */
void SVC_Handler(void)
{
  /* USER CODE BEGIN SVCall_IRQn 0 */

  /* USER CODE END SVCall_IRQn 0 */
  /* USER CODE BEGIN SVCall_IRQn 1 */

  /* USER CODE END SVCall_IRQn 1 */
}

/**
  * @brief This function handles Debug monitor.
  */
void DebugMon_Handler(void)
{
  /* USER CODE BEGIN DebugMonitor_IRQn 0 */

  /* USER CODE END DebugMonitor_IRQn 0 */
  /* USER CODE BEGIN DebugMonitor_IRQn 1 */

  /* USER CODE END DebugMonitor_IRQn 1 */
}

/**
  * @brief This function handles Pendable request for system service.
  */
void PendSV_Handler(void)
{
  /* USER CODE BEGIN PendSV_IRQn 0 */

  /* USER CODE END PendSV_IRQn 0 */
  /* USER CODE BEGIN PendSV_IRQn 1 */

  /* USER CODE END PendSV_IRQn 1 */
}

/**
  * @brief This function handles System tick timer.
  */
void SysTick_Handler(void)
{
  /* USER CODE BEGIN SysTick_IRQn 0 */

  /* USER CODE END SysTick_IRQn 0 */
  HAL_IncTick();
  /* USER CODE BEGIN SysTick_IRQn 1 */

  /* USER CODE END SysTick_IRQn 1 */
}

/******************************************************************************/
/* STM32F4xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32f4xx.s).                    */
/******************************************************************************/

/**
  * @brief This function handles EXTI line0 interrupt.
  */
void EXTI0_IRQHandler(void)
{
  /* USER CODE BEGIN EXTI0_IRQn 0 */

  /* USER CODE END EXTI0_IRQn 0 */
  HAL_GPIO_EXTI_IRQHandler(B1_Pin);
  /* USER CODE BEGIN EXTI0_IRQn 1 */

  /* USER CODE END EXTI0_IRQn 1 */
}

/**
  * @brief This function handles USART2 global interrupt.
  */
void USART2_IRQHandler(void)
{
  /* USER CODE BEGIN USART2_IRQn 0 */

  /* USER CODE END USART2_IRQn 0 */
  HAL_UART_IRQHandler(&huart2);
  /* USER CODE BEGIN USART2_IRQn 1 */

  /* USER CODE END USART2_IRQn 1 */
}

/**
  * @brief This function handles USB On The Go FS global interrupt.
  */
void OTG_FS_IRQHandler(void)
{
  /* USER CODE BEGIN OTG_FS_IRQn 0 */

  /* USER CODE END OTG_FS_IRQn 0 */
  HAL_HCD_IRQHandler(&hhcd_USB_OTG_FS);
  /* USER CODE BEGIN OTG_FS_IRQn 1 */

  /* USER CODE END OTG_FS_IRQn 1 */
}

/* USER CODE BEGIN 1 */
/* ==========================================================================
 * RTC_WKUP_IRQHandler
 *
 * Используется для пробуждения из SLEEP и STOP по RTC Wakeup Timer
 * (настраивается в PWR_EnterSleep()/PWR_EnterStop() в power_modes.c).
 *
 * ПОЛНОСТЬЮ ЗАМЕНЯЕТ стандартный HAL-обработчик.
 * HAL_RTCEx_RTCWakeUpTimerIRQHandler(&hrtc) НЕ вызывается намеренно —
 * вся логика (очистка флагов, g_rtc_wakeup) реализована здесь напрямую.
 * Причина: штатный HAL-обработчик снимает флаги в другом порядке и не даёт
 * доступа к "сырым" значениям регистров, нужным для диагностики
 * (g_irq_total/g_irq_exti_pr/g_irq_rtc_isr/g_irq_fake).
 *
 * Следствие: HAL_RTCEx_WakeUpTimerEventCallback() в power_modes.c
 * НЕ вызывается — это нормально, он там оставлен как заглушка.
 *
 * Порядок действий строго по RM0090:
 *  1. Захват снимков ДО любых сбросов
 *  2. Сброс EXTI PR22
 *  3. Проверка WUTF по снимку (не по текущему ISR!)
 *  4. Очистка WUTF (только если был установлен)
 *  5. Установка g_rtc_wakeup
 * ========================================================================== */
void RTC_WKUP_IRQHandler(void)
{
    /* Шаг 1: Захватить регистры в САМОМ НАЧАЛЕ, ДО любых сбросов.
     * Это нужно, чтобы диагностика (g_irq_exti_pr/g_irq_rtc_isr) отражала
     * реальное состояние на момент входа в прерывание, а не после того,
     * как мы сами уже что-то сбросили. */
    uint32_t snap_exti_pr = EXTI->PR;
    uint32_t snap_rtc_isr = RTC->ISR;

    g_irq_total++;
    g_irq_exti_pr = snap_exti_pr;
    g_irq_rtc_isr = snap_rtc_isr;

    /* Шаг 2: Сбросить EXTI PR22 (обязательно до выхода из IRQ, иначе
     * прерывание немедленно сработает повторно). */
    EXTI->PR = EXTI_PR_PR22;

    /* Шаг 3+4: Проверить WUTF по снимку, очистить если был.
     * Снятие защиты записи (WPR) обязательно для доступа к RTC->ISR. */
    RTC->WPR = 0xCAU;
    RTC->WPR = 0x53U;

    if (snap_rtc_isr & RTC_ISR_WUTF)
    {
        /* Реальное пробуждение от WUT */
        CLEAR_BIT(RTC->ISR, RTC_ISR_WUTF);
        RTC->WPR = 0xFFU;

        /* Шаг 5: Сигнализировать основному коду (PWR_EnterSleep/EnterStop
         * выходят из цикла ожидания по этому флагу). */
        g_rtc_wakeup = 1U;
        g_cb_count++;
        g_cb_tick = HAL_GetTick();
    }
    else
    {
        /* Ложное срабатывание (другой источник RTC или pending из прошлого).
         * Защиту записи закрываем обратно, g_rtc_wakeup НЕ трогаем, чтобы
         * основной цикл не вышел из сна по ошибке. */
        RTC->WPR = 0xFFU;
        g_irq_fake++;
    }
}

/* ==========================================================================
 * RTC_Alarm_IRQHandler
 * Нужен для выхода из STANDBY через Alarm A (Wakeup Timer в STANDBY
 * недоступен — аппаратно STANDBY поддерживает только Alarm/WKUP pin/IWDG).
 * Alarm A настраивается в PWR_EnterStandby() (power_modes.c).
 * hrtc доступен через #include "rtc.h"; дальнейшую обработку (снятие
 * флага ALRAF, колбэк) делает штатный HAL_RTC_AlarmIRQHandler().
 * ========================================================================== */
void RTC_Alarm_IRQHandler(void)
{
    HAL_RTC_AlarmIRQHandler(&hrtc);
}

/* USER CODE END 1 */
