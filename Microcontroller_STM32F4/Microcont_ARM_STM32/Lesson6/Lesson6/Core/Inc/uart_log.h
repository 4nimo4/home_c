/*
 * uart_log.h
 *
 *  Created on: 19 окт. 2026 г.
 *      Author: mikhail
 */

#ifndef UART_LOG_H
#define UART_LOG_H

#include <stdint.h>
#include <stdio.h>

/* Инициализация логгера. Вызывать как можно раньше (до MX_USART2_UART_Init),
 * чтобы сообщения, выводимые во время инициализации периферии
 * (например из MX_RTC_Init), не терялись, а буферизовались
 * и были отправлены позже одним пакетом. */
void UART_LogInit(void);

/* Вызвать сразу после MX_USART2_UART_Init() -
 * переводит логгер в режим прямой отправки
 * и сбрасывает накопленный буфер в UART. */
void UART_LogUartReady(void);

/* Восстанавливает состояние DIAG (ON/OFF) из RTC backup-регистра
 * (переживает RESET и выход из STANDBY).
 * Вызывать один раз после MX_RTC_Init(), до первого использования
 * UART_DiagString()/UART_DiagFmt() и до BOOT REPORT. */
void UART_DiagInit(void);

/* Безусловный вывод: статусы, RESULT, список команд и т.п.
 * Эти сообщения видны всегда, независимо от DIAG. */
void UART_SendString(const char *s);
void UART_SendFmt(const char *fmt, ...);

/* Диагностический вывод ([WUT], DBG, [WAKE], [STANDBY] и т.п.) -
 * показывается только если диагностика включена (DIAG ON). */
void UART_DiagString(const char *s);
void UART_DiagFmt(const char *fmt, ...);

/* Управление диагностикой */
void UART_SetDiag(uint8_t on);
uint8_t UART_GetDiag(void);

/* Разбор команды "DIAG ON" / "DIAG OFF" / "DIAG" (строка должна быть
 * уже обрезана от \r\n и приведена к верхнему регистру).
 * Возвращает 1, если команда распознана и обработана. */
uint8_t UART_HandleDiagCommand(const char *cmd);

/* Добавляет временную метку [сек.мс] в начало строки лога */
void UART_LogTimestamp(void);

#endif
