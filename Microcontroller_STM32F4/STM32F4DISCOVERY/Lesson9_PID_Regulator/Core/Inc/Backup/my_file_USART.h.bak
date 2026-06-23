/*
 * my_file_USART.h
 *
 * Интерфейс модуля работы с USART2 (консоль ПК) и USART3 (линк с Arduino)
 * для платы STM32F4‑Discovery.
 *
 * Назначение:
 *   - USART2: текстовая консоль к ПК (через USB‑UART, FTDI), приём строковых
 *     команд и вывод логов.
 *   - USART3: двунаправленный бинарный обмен с Arduino UNO R4 WiFi
 *     по простому протоколу кадров [0x55][CMD][CRC_L][CRC_H].
 *
 * Основные функции:
 *   - USART_Init()           — разовая инициализация подсистемы USART.
 *   - USART_Task()           — периодическая задача, вызывается в while(1).
 *   - USART_CommandHandler() — обработка одной принятой строки команды с USART2.
 *   - USART2_ConsoleStart()  — запуск приёма консоли по USART2 (ReceiveToIdle).
 *   - USART3_LinkStart/Stop()— логическое включение/выключение линка по USART3.
 *   - USART3_SendFrame()     — отправка кадра с CRC16‑CCITT на Arduino по USART3.
 */

#ifndef INC_MY_FILE_USART_H_
#define INC_MY_FILE_USART_H_

#include "main.h"

/**
 * @brief Инициализация подсистемы USART.
 *
 * Делает:
 *   - включает приём команд с ПК по USART2 (через USART2_ConsoleStart);
 *   - запускает прерывания приёма по USART3 (1 байт) для связи с Arduino;
 *   - сбрасывает внутренние флаги (линк, лог, счётчики и т.п.).
 *
 * Вызывать один раз из main() после инициализации HAL и GPIO.
 */
void USART_Init(void);

/**
 * @brief Обработчик принятой строки команды с USART2.
 *
 * Команда приходит уже в виде C‑строки (без '\r'/'\n', с завершающим '\0').
 * Здесь выполняется разбор и реакция на команды:
 *   - on/off/toggle/blink/speed/status
 *   - u2_on/u2_off, u3_on/u3_off
 *   - A/a/B/b/S, crc_ok/crc_bad, help
 *
 * Обычно эту функцию вызывает HAL_UARTEx_RxEventCallback() после того,
 * как соберёт полную строку из входного потока USART2.
 *
 * @param buf  Указатель на буфер с текстом команды (C‑строка).
 * @param size Длина полезных данных (может не использоваться).
 */
void USART_CommandHandler(uint8_t *buf, uint16_t size);

/**
 * @brief Главная задача USART, вызываемая в основном цикле while(1).
 *
 * Внутри:
 *   - раз в 1 секунду отправляет "тик" (HAL_GetTick) по USART2, если включён
 *     режим u2_on;
 *   - обслуживает мигание LD3 в режиме blink;
 *   - реагирует на нажатие кнопки (button_pressed_flag) и, при необходимости,
 *     отправляет кадр 'B'/'b' по USART3;
 *   - гасит LED‑индикаторы LD4/LD5 после коротких вспышек TX/RX.
 */
void USART_Task(void);

/**
 * @brief Запуск приёма по UART2 (консоль ПК).
 *
 * Использует HAL_UARTEx_ReceiveToIdle_IT(&huart2, ...), чтобы принимать
 * произвольные по длине строки из терминала на ПК.
 *
 * Обычно вызывается из USART_Init(), отдельно вызывать не требуется.
 */
void USART2_ConsoleStart(void);

/**
 * @brief Логическое включение линка с Arduino по USART3.
 *
 * Устанавливает внутренний флаг usart3_link_enabled и гарантирует запуск
 * приёма по 1 байту (HAL_UART_Receive_IT). Без включённого линка некоторые
 * команды с консоли (A/a/B/b/S, crc_ok/crc_bad) игнорируются.
 */
void USART3_LinkStart(void);

/**
 * @brief Логическое выключение линка с Arduino по USART3.
 *
 * Сбрасывает внутренний флаг usart3_link_enabled. Физически UART3 не
 * останавливается (приём по прерыванию может оставаться активным),
 * но команды с консоли, требующие обмена с Arduino, перестают работать.
 */
void USART3_LinkStop(void);

/**
 * @brief Отправка кадра по USART3 в сторону Arduino.
 *
 * Формат кадра:
 *   [0] STX   = 0x55        — стартовый байт;
 *   [1] CMD   — байт команды (ASCII символ: 'A','a','B','b','S', ...);
 *   [2] CRC_L — младший байт CRC16‑CCITT от буфера { CMD };
 *   [3] CRC_H — старший байт CRC16‑CCITT от буфера { CMD }.
 *
 * CRC‑алгоритм:
 *   - полином 0x1021, init = 0xFFFF, без финального XOR.
 *
 * @param cmd Байтовый код команды, который должен быть отправлен в поле CMD.
 */
void USART3_SendFrame(uint8_t cmd);

#endif /* INC_MY_FILE_USART_H_ */
