/*
 *  my_uart.h
 *
 *  Created on: Jun 15, 2026
 *      Author: mikhail
 *
 * Простой интерфейс вывода строк через USART2 (FTDI).
 * Использует дескриптор huart2, сгенерированный CubeMX.
 */

#ifndef INC_MY_UART_H_
#define INC_MY_UART_H_

#include <stdint.h>

/**
 * @brief Инициализирует внутреннюю ссылку на huart2.
 *        Должен вызываться после MX_USART2_UART_Init().
 */
void MyUART_Init(void);

/**
 * @brief Передаёт AS-IS строку по UART2 (без добавления \r\n).
 */
void MyUART_SendString(const char *s);

/**
 * @brief Передаёт строку по UART2 и добавляет "\r\n" в конце.
 */
void MyUART_SendLine(const char *s);

#endif /* INC_MY_UART_H_ */
