#ifndef INC_MY_FILE_USART_H_
#define INC_MY_FILE_USART_H_

#include "main.h"

/*
 * Модуль my_file_USART:
 *   - Обработка консоли по USART2 (ПК ↔ STM32).
 *   - Связь с Arduino UNO R4 WiFi по USART3.
 *   - Парсинг текстовых команд, управление светодиодами и обменом.
 */

/**
 * @brief Инициализация USART‑подсистемы.
 *
 * Делает:
 *   - запускает приём консольных команд по USART2 (ReceiveToIdle);
 *   - включает линк с Arduino по USART3 (приём по 1 байту в прерывании);
 *   - сбрасывает внутренние флаги логирования/состояний.
 *
 * Вызывать один раз из main() после инициализации HAL и GPIO.
 */
void USART_Init(void);

/**
 * @brief Обработчик принятой команды (строки из UART2).
 *
 * На вход приходит C‑строка без '\r'/'\n', но с завершающим '\0'.
 * Здесь разбираются команды:
 *   on/off/toggle/blink/speed/status/u2_on/u2_off/u3_on/u3_off/A/a/B/b/S/help.
 *
 * Обычно вызывается только из колбэка HAL_UARTEx_RxEventCallback().
 *
 * @param buf  указатель на буфер с данными (C‑строка)
 * @param size длина полезных данных (может не использоваться)
 */
void USART_CommandHandler(uint8_t *buf, uint16_t size);

/**
 * @brief Главная задача USART, вызывать в основном цикле while(1).
 *
 * Делает:
 *   - при u2_on раз в секунду отправляет «тик» (значение HAL_GetTick()) по USART2;
 *   - обслуживает режим мигания LD3 (blink);
 *   - реагирует на нажатие кнопки (button_pressed_flag) и шлёт 'B'/'b' по USART3;
 *   - гасит LD5 после вспышки по приёму команды;
 *   - гасит LD4 после вспышки по передаче байта по USART3.
 */
void USART_Task(void);

/**
 * @brief Запуск приёма по UART2 (консоль, ПК).
 *
 * Включает HAL_UARTEx_ReceiveToIdle_IT(&huart2, ...),
 * чтобы принимать строки из терминала на ПК.
 *
 * Обычно вызывается внутри USART_Init().
 */
void USART2_ConsoleStart(void);

/**
 * @brief Отправка одного байта на Arduino по USART3.
 *
 * Используется для протокола команд между STM32 и Arduino:
 *   'A'/'a'/'B'/'b'/'S' и т.п.
 * Внутри кратко зажигает LD4 (TX‑индикатор), гашение по таймеру в USART_Task().
 *
 * @param b байт (символ) для отправки по USART3
 */
void USART3_SendByte(uint8_t b);

/**
 * @brief Явный запуск линка с Arduino по USART3.
 *
 * Устанавливает флаг usart3_link_enabled и запускает приём по 1 байту
 * (HAL_UART_Receive_IT). В текущей реализации используется для совместимости.
 */
void USART3_LinkStart(void);

/**
 * @brief Остановка линка с Arduino по USART3.
 *
 * Сейчас только сбрасывает флаг usart3_link_enabled. Линию UART3 физически
 * не выключает, но может использоваться в более сложных сценариях.
 */
void USART3_LinkStop(void);

#endif /* INC_MY_FILE_USART_H_ */
