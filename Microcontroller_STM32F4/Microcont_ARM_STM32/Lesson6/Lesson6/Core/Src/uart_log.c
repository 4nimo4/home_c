/*
 * uart_log.c
 *
 *  Created on: 19 окт. 2026 г.
 *      Author: mikhail
 */
#include "uart_log.h"
#include "usart.h"
#include "rtc.h"
#include <stdarg.h>
#include <string.h>

#define UART_PREBUF_SIZE 1024U

/* RTC backup-регистр для хранения состояния DIAG.
 * DR1 занят под маркер STANDBY wake — используем DR2. */
#define DIAG_BKP_REG    RTC_BKP_DR2
#define DIAG_MAGIC_ON   0x44494131U /* "DIA1" */
#define DIAG_MAGIC_OFF  0x44494130U /* "DIA0" */

static volatile uint8_t g_uartReady   = 0;
static volatile uint8_t g_diagEnabled = 0; /* по умолчанию диагностика выключена */

static char     g_preBuf[UART_PREBUF_SIZE];
static uint16_t g_preLen = 0;

/* Низкоуровневая отправка: пока UART не готов - копим в буфер,
 * как только готов - шлём напрямую. */
static void UART_RawWrite(const char *data, uint16_t len)
{
  if (len == 0U) return;

  if (!g_uartReady)
  {
    uint16_t room = (uint16_t)(UART_PREBUF_SIZE - g_preLen);
    if (room == 0U) return; /* буфер переполнен - отбрасываем, лишь бы не зависнуть */
    uint16_t toCopy = (len > room) ? room : len;
    memcpy(&g_preBuf[g_preLen], data, toCopy);
    g_preLen = (uint16_t)(g_preLen + toCopy);
    return;
  }

  HAL_UART_Transmit(&huart2, (uint8_t*)data, len, 100U);
}

void UART_LogInit(void)
{
  g_uartReady   = 0;
  g_preLen      = 0;
  g_diagEnabled = 0; /* окончательное значение восстановится позже в UART_DiagInit() */
}

void UART_LogUartReady(void)
{
  __HAL_UART_CLEAR_OREFLAG(&huart2);

  /* Сбрасываем всё, что накопилось во время инициализации периферии
   * (например, сообщения из MX_RTC_Init), одним пакетом */
  if (g_preLen > 0U)
  {
    HAL_UART_Transmit(&huart2, (uint8_t*)g_preBuf, g_preLen, 200U);
    g_preLen = 0U;
  }

  g_uartReady = 1;
}

void UART_DiagInit(void)
{
  /* hrtc должен быть уже инициализирован (вызывать после MX_RTC_Init()) */
  uint32_t v = HAL_RTCEx_BKUPRead(&hrtc, DIAG_BKP_REG);

  if (v == DIAG_MAGIC_ON)
  {
    g_diagEnabled = 1U;
  }
  else
  {
    /* DIAG_MAGIC_OFF или "мусор" (первый холодный старт, backup-домен
     * только что сброшен) — в обоих случаях безопасное значение OFF */
    g_diagEnabled = 0U;
    HAL_RTCEx_BKUPWrite(&hrtc, DIAG_BKP_REG, DIAG_MAGIC_OFF);
  }
}

void UART_SendString(const char *s)
{
  if (!s) return;
  UART_RawWrite(s, (uint16_t)strlen(s));
}

void UART_SendFmt(const char *fmt, ...)
{
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0)
  {
    if (n > (int)sizeof(buf)) n = (int)sizeof(buf);
    UART_RawWrite(buf, (uint16_t)n);
  }
}

void UART_DiagString(const char *s)
{
  if (!g_diagEnabled) return;
  UART_SendString(s);
}

void UART_DiagFmt(const char *fmt, ...)
{
  if (!g_diagEnabled) return;

  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n > 0)
  {
    if (n > (int)sizeof(buf)) n = (int)sizeof(buf);
    UART_RawWrite(buf, (uint16_t)n);
  }
}

void UART_SetDiag(uint8_t on)
{
  g_diagEnabled = on ? 1U : 0U;

  /* Сохраняем немедленно, чтобы значение пережило RESET / STANDBY */
  HAL_RTCEx_BKUPWrite(&hrtc, DIAG_BKP_REG,
                       g_diagEnabled ? DIAG_MAGIC_ON : DIAG_MAGIC_OFF);

  UART_SendFmt("DIAG %s\r\n", g_diagEnabled ? "ON" : "OFF");
}

uint8_t UART_GetDiag(void)
{
  return g_diagEnabled;
}

uint8_t UART_HandleDiagCommand(const char *cmd)
{
  if (!cmd) return 0;

  if (strcmp(cmd, "DIAG ON") == 0)
  {
    UART_SetDiag(1);
    return 1;
  }
  if (strcmp(cmd, "DIAG OFF") == 0)
  {
    UART_SetDiag(0);
    return 1;
  }
  if ((strcmp(cmd, "DIAG") == 0) || (strcmp(cmd, "DIAG ?") == 0))
  {
    UART_SendFmt("DIAG is %s (use: DIAG ON | DIAG OFF)\r\n",
                 g_diagEnabled ? "ON" : "OFF");
    return 1;
  }
  return 0;
}

void UART_LogTimestamp(void)
{
  uint32_t ms  = HAL_GetTick();
  uint32_t sub = SysTick->LOAD - SysTick->VAL;
  uint32_t us  = sub / (SystemCoreClock / 1000000U);
  UART_SendFmt("[%lu.%03lu] ", (unsigned long)ms, (unsigned long)(us % 1000U));
}
