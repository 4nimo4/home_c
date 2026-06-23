/*
 *  my_uart.c
 *
 *  Created on: Jun 15, 2026
 *      Author: mikhail
 *
 * Обёртка над USART2 для удобной отправки строк.
 * Ориентирована на работу через FTDI‑адаптер и Arduino IDE.
 */

#include "my_uart.h"
#include "usart.h"     // сгенерированный CubeMX, объявляет extern UART_HandleTypeDef huart2
#include <string.h>

extern UART_HandleTypeDef huart2;

// Внутренняя ссылка на используемый UART
static UART_HandleTypeDef *s_uart = NULL;

/**
 * @brief Инициализирует модуль UART-обёртки.
 *        Просто сохраняет указатель на huart2.
 */
void MyUART_Init(void)
{
    s_uart = &huart2;
}

/**
 * @brief Отправляет произвольную строку по UART2.
 *        Символы \r и \n НЕ добавляются автоматически.
 */
void MyUART_SendString(const char *s)
{
    if (!s_uart || !s) return;

    size_t len = strlen(s);
    if (len == 0) return;

    HAL_UART_Transmit(s_uart, (uint8_t*)s, (uint16_t)len, 100);
}

/**
 * @brief Отправляет строку по UART2 с переводом строки в конце.
 *        Сначала посылает s, затем "\r\n".
 */
void MyUART_SendLine(const char *s)
{
    MyUART_SendString(s);
    MyUART_SendString("\r\n");
}
