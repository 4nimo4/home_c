/* ============================================================================
 * Файл: psu_uart.c
 * Назначение:
 *   Формирование и передача диагностических сообщений источника питания
 *   через USART2.
 *
 * Аппаратная часть:
 *   USART2 настроен CubeMX и описан в usart.c. На STM32F4Discovery он
 *   обычно используется через виртуальный COM-порт ST-LINK.
 *
 * Особенности работы:
 *   - Передача сделана блокирующей через HAL_UART_Transmit().
 *   - Лог отправляется редко: штатно раз в 250 мс и дополнительно только
 *     по диагностическим событиям, поэтому его длительность допустима для
 *     данной лабораторной установки.
 *   - Буфер строки имеет фиксированный размер. Если форматированная строка
 *     не поместилась, передача пропускается целиком. Это исключает вывод
 *     обрезанного лога с вводящими в заблуждение полями.
 *   - В UART печатается VOUT из UI-ветки и I из сглаженной токовой ветки.
 *     PID и защита работают с другими, быстрыми измерениями VPID/IFAST.
 * ========================================================================== */

#include "psu_uart.h"
#include "usart.h"

#include <stdio.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Дескриптор USART2 создаётся CubeMX в usart.c.
 * Объявление оставлено здесь явно, чтобы модуль UART не зависел от
 * внутренней структуры сгенерированного файла.
 * -------------------------------------------------------------------------- */
extern UART_HandleTypeDef huart2;

/* --------------------------------------------------------------------------
 * Размер локального буфера полной строки лога.
 *
 * Размер выбран с запасом для всех числовых полей, знаков, длинного текста
 * PID-статуса и завершающего CRLF. Увеличение числа полей в будущем требует
 * одновременно проверить этот размер.
 * -------------------------------------------------------------------------- */
#define PSU_UART_LOG_BUFFER_SIZE  300u

/* --------------------------------------------------------------------------
 * Тайм-аут одной блокирующей передачи UART, мс.
 *
 * Скорость USART2 — 115200 бод. Обычная строка лога занимает существенно
 * меньше указанного времени, а запас нужен на случай кратковременной
 * задержки драйвера или ST-LINK.
 * -------------------------------------------------------------------------- */
#define PSU_UART_TX_TIMEOUT_MS    200u

void psu_uart_init(void)
{
    static const char msg[] = "=== PSU BOOT OK ===\r\n";

    /*
     * Конфигурация USART2 уже должна быть выполнена MX_USART2_UART_Init()
     * до вызова этой функции. Сообщение помогает убедиться, что приложение
     * загрузилось и COM-порт принимает данные.
     */
    (void)HAL_UART_Transmit(&huart2,
                            (uint8_t *)msg,
                            (uint16_t)strlen(msg),
                            PSU_UART_TX_TIMEOUT_MS);
}

void psu_uart_log(uint32_t ms, uint8_t active,
                  float set_v, float vout_v, float dv_v,
                  float current_ui_ma, float di_ma,
                  float current_fast_ma,
                  uint8_t overcurrent_count, uint8_t fault_overcurrent,
                  uint16_t ccr, uint16_t ccr_ff,
                  float load_ff_ccr, float pid_i_part,
                  float pid_ref_v, float pid_input_v, float pid_error_v,
                  int32_t pid_dccr, const char *pid_status,
                  float fault_current_ma, uint16_t vref_raw2,
                  float pid_ref_ccr)
{
    char buf[PSU_UART_LOG_BUFFER_SIZE];
    uint32_t sec;
    int n;

    /*
     * При отключённом журнале не выполняем даже snprintf().
     * Форматирование float на STM32 относительно дорого, поэтому этот
     * ранний выход уменьшает нагрузку на процессор в рабочих тестах.
     */
    if (PSU_UART_LOG_ENABLED == 0u)
    {
        return;
    }

    /* Преобразуем миллисекунды в удобный таймстамп HH:MM:SS. */
    sec = ms / 1000u;

    /*
     * Внутренние токовые величины хранятся в миллиамперах, но лог выводит
     * их в амперах. Это даёт единый формат с четырьмя знаками после точки:
     * например 57.7 мА отображается как 0.0577A.
     *
     * float явно приводится к double, поскольку variadic-функция snprintf()
     * получает вещественные аргументы именно в виде double.
     */
    n = snprintf(
        buf,
        sizeof(buf),

        "%02lu:%02lu:%02lu ACT=%u SET=%.2f VOUT=%.4f DV=%+.4f "
        "I=%.4fA DI=%+.4fA IFAST=%.4fA "
        "CCR=%u CCRFF=%u DCCR=%+ld LOADFF=%+.1f IPART=%.1f "
        "PID=%s PREF=%.4fV REFCCR=%.0f VPID=%.4fV EPID=%+.4fV "
        "OC=%u/3 FAULT=%u IFAULT=%.4fA VREFRAW2=%u\r\n",

        (unsigned long)((sec / 3600u) % 100u),
        (unsigned long)((sec / 60u) % 60u),
        (unsigned long)(sec % 60u),

        (unsigned int)active,
        (double)set_v,
        (double)vout_v,
        (double)dv_v,

        (double)(current_ui_ma / 1000.0f),
        (double)(di_ma / 1000.0f),
        (double)(current_fast_ma / 1000.0f),

        (unsigned int)ccr,
        (unsigned int)ccr_ff,
        (long)pid_dccr,
        (double)load_ff_ccr,
        (double)pid_i_part,

        (pid_status != NULL) ? pid_status : "?",
        (double)pid_ref_v,
        (double)pid_ref_ccr,
        (double)pid_input_v,
        (double)pid_error_v,

        (unsigned int)overcurrent_count,
        (unsigned int)fault_overcurrent,
        (double)(fault_current_ma / 1000.0f),
        (unsigned int)vref_raw2
    );

    /*
     * snprintf() возвращает:
     *   n > 0              — число символов без завершающего '\0';
     *   n >= sizeof(buf)   — строка была бы обрезана.
     *
     * Усечённые логи не отправляются, так как частично выведенная строка
     * усложняет разбор в терминале и может ошибочно выглядеть как
     * корректные диагностические данные.
     */
    if ((n > 0) && (n < (int)sizeof(buf)))
    {
        (void)HAL_UART_Transmit(&huart2,
                                (uint8_t *)buf,
                                (uint16_t)n,
                                PSU_UART_TX_TIMEOUT_MS);
    }
}

void psu_uart_debug(const char *msg)
{
    /*
     * Сервисные сообщения не подчиняются PSU_UART_LOG_ENABLED.
     * Это позволяет видеть, например, BOOT или аварийный текст даже при
     * выключенном периодическом журнале.
     */
    if (msg == NULL)
    {
        return;
    }

    (void)HAL_UART_Transmit(&huart2,
                            (uint8_t *)msg,
                            (uint16_t)strlen(msg),
                            PSU_UART_TX_TIMEOUT_MS);
}



