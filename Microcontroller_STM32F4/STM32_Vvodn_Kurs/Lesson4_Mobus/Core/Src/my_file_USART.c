/*
 * Проект: STM32F407 Discovery <-> ПК (FTDI, USART2) и Arduino UNO R4 WiFi (USART3)
 *
 * Назначение:
 *   - USART2 (PA2/PA3)  → консоль ПК через USB-UART адаптер (FTDI FT232R).
 *   - USART3 (PD8/PB11) → линк с Arduino UNO R4 WiFi (Serial1, пины 0/1).
 *   - Управление светодиодами STM32 (LD3/LD5) и матрицей UNO R4 через простые команды.
 *
 * ---------------------------------------------------------
 * 1. Подключение STM32F407 Discovery к ПК (USART2 -> FTDI)
 * ---------------------------------------------------------
 *
 *   STM32F4 Discovery       FTDI FT232R USB-UART
 *   -----------------       ---------------------
 *   PA2  (USART2_TX)   -->  RX
 *   PA3  (USART2_RX)   <--  TX
 *   GND                 --  GND  (обязателен общий ground)
 *
 *   В CubeMX:
 *     - USART2: 115200, 8N1.
 *     - PA2 как USART2_TX, PA3 как USART2_RX.
 *
 *   На стороне ПК:
 *     - Открыть порт FTDI (например, moserial/minicom) на 115200 8N1.
 *     - Через консоль доступны команды:
 *       on/off/toggle/blink/speed/status/u2_on/u2_off/u3_on/u3_off/help
 *
 * ------------------------------------------------------------
 * 2. Подключение STM32F407 Discovery к Arduino UNO R4 WiFi
 *    (USART3 -> Serial1 UNO R4)
 * ------------------------------------------------------------
 *
 *   На Arduino UNO R4 WiFi:
 *     - Serial  = USB (к ПК).
 *     - Serial1 = пины 1 (TX1) и 0 (RX1) — внешний UART.
 *
 *   STM32F4 Discovery       Arduino UNO R4 WiFi
 *   -----------------       -------------------
 *   PD8 (USART3_TX)   -->  pin 0 (RX1)
 *   PB11(USART3_RX)   <--  pin 1 (TX1)
 *   GND               --  GND  (общий ground STM32+Arduino)
 *
 *   В CubeMX:
 *     - Включить USART3, выбрать нужные пины (PD8/PB11).
 *     - Настройки: 115200, 8N1.
 *
 *   На Arduino UNO R4 WiFi:
 *     - В скетче использовать Serial1.begin(115200).
 *     - Матрица Arduino_LED_Matrix отображает:
 *         - RX‑точку (приём от STM32),
 *         - TX‑точку (передача к STM32),
 *         - WORK‑точку (рабочий LED).
 *
 * ---------------------------------------------------------
 * 3. Логика команд и обмена
 * ---------------------------------------------------------
 *
 *   USART2 (консоль ПК):
 *     - Команда "help" выводит список доступных команд.
 *     - "on/off/toggle/blink/speed/status" — управление LD3 на STM32.
 *     - "u2_on/u2_off"  — включение/выключение потока "тиков" по USART2 (раз в 1 с).
 *     - "u3_on/u3_off"  — включение/выключение Modbus‑мастера по USART3
 *                         (опрос Arduino и лог в консоль).
 *
 *   USART3 (STM32 <-> Arduino UNO R4 WiFi):
 *     - В данном варианте проекта поверх USART3 работает Modbus RTU master:
 *         STM32F4 → мастер,
 *         Arduino UNO R4 WiFi → slave.
 *     - STM32 периодически шлёт запрос ReadHoldingRegs(0x01, 0, 2),
 *       а ответы и ошибки выводит в консоль USART2.
 *
 *   Дополнительно:
 *     - Нажатие кнопки на STM32 (обработчик в my_file_LED.c) устанавливает
 *       флаг button_pressed_flag. В этой версии кода по кнопке пока ничего
 *       не отправляется, но место для этой логики оставлено в USART_Task().
 *     - LD5 на STM32 кратко мигает при приёме любой корректной команды по USART2.
 *     - LD4 мигает при передаче данных в консоль (USART2).
 *
 * Файлы:
 *   - my_file_USART.h / my_file_USART.c — логика USART2/USART3, парсер команд,
 *                                         задачи мигания и логов, интеграция с Modbus‑мастером.
 *   - my_file_LED.h / my_file_LED.c     — обработка кнопки и базовое управление
 *                                         светодиодами STM32 (LD3, LD4, LD5).
 */

/*
 * my_file_USART.c
 *
 * Модуль, отвечающий за:
 *   - работу консоли по USART2 (приём команд, отправка ответов);
 *   - вспомогательные «технические» функции (тиковый поток, help, status);
 *   - интеграцию с Modbus RTU master поверх USART3 (опрос Arduino / другого slave);
 *   - простую индикацию состояний (мигание LD3, вспышки LD4/LD5).
 *
 * Сценарий использования:
 *   - USART_Init() вызывается один раз после инициализации UART2/UART3 (MX_USARTx_Init).
 *   - В главном цикле while(1) вызывается USART_Task().
 *   - Приём команд с консоли реализован через HAL_UARTEx_ReceiveToIdle_IT()
 *     и коллбэк HAL_UARTEx_RxEventCallback().
 *   - Приём байтов Modbus по USART3 реализован через HAL_UART_Receive_IT()
 *     и коллбэк HAL_UART_RxCpltCallback(), который передаёт байты в стек Modbus.
 *
 * Поверх этого модуля построен учебный интерфейс:
 *   - команды on/off/toggle/blink/speed/status;
 *   - u2_on/u2_off для периодического текста по USART2;
 *   - u3_on/u3_off для старта/остановки Modbus‑опроса по USART3.
 */

#include "my_file_USART.h"

#include "my_modbus_master.h"
#include "my_modbus_crc.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "my_file_LED.h"      // button_pressed_flag
#include "main.h"

// Объекты UART, сгенерированные CubeMX (объявлены в другом модуле)
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;

// ================= КОНФИГУРАЦИЯ =================

// Максимальная длина одной командной строки, вводимой с консоли по USART2.
// Команда длиннее этого значения будет либо обрезана, либо сброшена.
#define RX_LINE_BUF_SIZE    128

// Время (в мс), на которое включается LD5 при приёме команды.
#define LD5_FLASH_TIME_MS   50u

// Время (в мс), на которое включается LD4 при передаче текста в консоль.
#define LD4_FLASH_TIME_MS   30u

// ================= ВНУТРЕННИЕ ПЕРЕМЕННЫЕ =================

// Буфер для накопления одной строки из консоли (USART2).
// rx_pos — текущая позиция записи в этом буфере.
static char     rx_line[RX_LINE_BUF_SIZE];
static uint16_t rx_pos = 0;

// Временный буфер приёма USART2 для режима ReceiveToIdle.
// HAL кладёт принятый блок данных в этот буфер и вызывает RxEventCallback.
static uint8_t input_buffer[100] = {0};

// Флаги и таймеры вспышки LD5 при успешном приёме команды по USART2.
static uint8_t  ld5_rx_flash_active   = 0;
static uint32_t ld5_rx_flash_deadline = 0;

// Флаги и таймеры вспышки LD4 при передаче данных по USART2.
static uint8_t  ld4_tx_flash_active   = 0;
static uint32_t ld4_tx_flash_deadline = 0;

// Глобальный байт для приёма от USART3 (Modbus).
// Здесь — единственное определение переменной.
// В my_modbus_master.c эта переменная объявлена как extern.
uint8_t usart3_rx_byte = 0;

// Флаг: включена ли периодическая отправка «тиков» (значений HAL_GetTick())
// в консоль по USART2.
static uint8_t usart2_stream_enabled = 0;

// Флаг: включён ли сам Modbus‑линк (опрос slave по USART3).
static uint8_t usart3_link_enabled = 0;

// Флаг: включено ли логирование Modbus‑событий (OK/ERR) в консоль USART2.
static uint8_t usart3_log_enabled = 0;

// Параметры режима мигания светодиода LD3 (учебный функционал).
static uint8_t  blink_enabled   = 0;     // флаг «режим мигания включён»
static uint32_t blink_period_ms = 500;   // текущий период мигания LD3, мс
static uint32_t blink_ts        = 0;     // отметка времени последнего переключения
static uint8_t  led3_state      = 0;     // текущее состояние LD3 (0 = OFF, 1 = ON)

// Время последней отправки «тика» по USART2 (для usart2_stream_enabled).
static uint32_t usart_ts        = 0;

// Параметры для простой антидребезговой обработки кнопки.
static uint32_t button_debounce_ms = 150;
static uint32_t button_last_ts     = 0;

// Таймер для периодического Modbus‑опроса по USART3.
static uint32_t mb_ts = 0;

// ================= ТЕКСТ HELP =================

// Статический текст помощи, выводимый по команде "help".
static const char help_text[] =
    "Commands:\r\n"
    "  on        - LED3 ON\r\n"
    "  off       - LED3 OFF\r\n"
    "  toggle    - LED3 toggle\r\n"
    "  blink     - LED3 blink\r\n"
    "  speed=N   - blink period ms (50..5000)\r\n"
    "  status    - show current state\r\n"
    "  u2_on     - start tick stream on USART2\r\n"
    "  u2_off    - stop  tick stream on USART2\r\n"
    "  u3_on     - enable Modbus master on USART3 (poll & log)\r\n"
    "  u3_off    - disable Modbus master and its log\r\n"
    "  help      - this help\r\n";

// ================= ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ =================

/**
 * @brief  Отправляет ASCIIZ‑строку в консоль по USART2 и кратко зажигает LD4.
 *
 * Функция блокирующая, использует HAL_UART_Transmit с таймаутом 100 мс.
 * Предназначена только для отладочной/учебной консольной печати,
 * а не для высокоскоростных потоков данных.
 *
 * @param s  Указатель на строку в формате C (заканчивается '\0').
 */
static void usart_send_str(const char *s)
{
    HAL_UART_Transmit(&huart2, (uint8_t*)s, strlen(s), 100);

    // Визуальная индикация: LD4 загорается на короткое время.
    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
    ld4_tx_flash_active   = 1;
    ld4_tx_flash_deadline = HAL_GetTick() + LD4_FLASH_TIME_MS;
}

/**
 * @brief  Задача мигания LD3 в режиме blink.
 *
 * Если режим мигания включён (blink_enabled == 1),
 * функция проверяет, прошёл ли период blink_period_ms с момента
 * последнего переключения, и если да — инвертирует состояние LD3.
 */
static void USART_BlinkTask(void)
{
    if (blink_enabled && (HAL_GetTick() - blink_ts >= blink_period_ms))
    {
        blink_ts = HAL_GetTick();
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
        led3_state = !led3_state;
    }
}

// ================= ИНИЦИАЛИЗАЦИЯ =================

/**
 * @brief  Инициализация USART‑логики (консоль + Modbus‑линк).
 *
 * Вызывается один раз после инициализации UART2 и UART3 в CubeMX‑коде:
 *   MX_USART2_UART_Init();
 *   MX_USART3_UART_Init();
 *
 * Внутри:
 *   - запускает консоль по USART2 в режиме ReceiveToIdle;
 *   - сбрасывает флаги потоков/логов;
 *   - устанавливает начальные параметры мигания LD3;
 *   - запускает прерывание приёма по USART3 (Modbus).
 */
void USART_Init(void)
{
    // Старт консоли (USART2) — включение приёма данных до «тишины» (idle).
    USART2_ConsoleStart();

    // По умолчанию потоки и Modbus‑линк выключены.
    usart2_stream_enabled = 0;
    usart3_link_enabled   = 0;
    usart3_log_enabled    = 0;

    // Настройка класса поведения LD3: изначально выключен и без мигания.
    blink_enabled   = 0;
    blink_period_ms = 500;
    led3_state      = 0;

    // Запуск приёма по USART3 (Modbus).
    // Это может дублировать запуск в ModbusMaster_Init, но лишним не будет.
    HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
}

// ================= ОБРАБОТКА КОМАНД С КОНСОЛИ (USART2) =================

/**
 * @brief  Обрабатывает одну команду, пришедшую из консоли (USART2).
 *
 * На вход подаётся нуль‑терминированная строка (без \r\n),
 * которая уже собрана из последовательности байтов в RxEventCallback.
 *
 * Команды:
 *   - on/off/toggle/blink/speed=N/status  – управление LD3 и вывод состояния;
 *   - u2_on/u2_off                        – включение/выключение тиков по USART2;
 *   - u3_on/u3_off                        – включение/выключение Modbus‑опроса и лога;
 *   - help                                – вывод текста помощи;
 *   - любая другая строка                 – "ERROR".
 *
 * При каждом корректно полученном вводе (включая "ERROR") кратко загорается LD5.
 *
 * @param buf   Указатель на буфер с командой (ASCIIZ‑строка или просто массив символов).
 * @param size  Длина принятой строки без завершающего нуля (для справки, внутри не используется).
 */
void USART_CommandHandler(uint8_t *buf, uint16_t size)
{
    (void)size;
    const char *cmd = (char*)buf;
    char reply[256] = {0};

    // Визуальная индикация активности консоли:
    // при любой команде LD5 кратко загорается.
    HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_SET);
    ld5_rx_flash_active   = 1;
    ld5_rx_flash_deadline = HAL_GetTick() + LD5_FLASH_TIME_MS;

    // --- Разбор команд ---

    if (strcmp(cmd, "on") == 0)
    {
        // Принудительное включение LD3, без мигания.
        blink_enabled = 0;
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET);
        led3_state = 1;
        strcpy(reply, "OK\r\n");
    }
    else if (strcmp(cmd, "off") == 0)
    {
        // Принудительное выключение LD3, без мигания.
        blink_enabled = 0;
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_RESET);
        led3_state = 0;
        strcpy(reply, "OK\r\n");
    }
    else if (strcmp(cmd, "blink") == 0)
    {
        // Включение режима мигания LD3 с текущим периодом.
        blink_enabled = 1;
        strcpy(reply, "OK\r\n");
    }
    else if (strncmp(cmd, "speed=", 6) == 0)
    {
        // Установка периода мигания LD3 (в миллисекундах).
        int val = atoi(cmd + 6);
        if (val >= 50 && val <= 5000)
        {
            blink_period_ms = (uint32_t)val;
            strcpy(reply, "OK\r\n");
        }
        else
        {
            // Значение вне допустимого диапазона.
            strcpy(reply, "ERROR\r\n");
        }
    }
    else if (strcmp(cmd, "toggle") == 0)
    {
        // Однократное переключение состояния LD3 и выход из режима мигания.
        blink_enabled = 0;
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
        led3_state = !led3_state;
        strcpy(reply, "OK\r\n");
    }
    else if (strcmp(cmd, "help") == 0)
    {
        // Вывод текста помощи. Дополнительный "OK" не нужен.
        usart_send_str(help_text);
        reply[0] = '\0';
    }
    else if (strcmp(cmd, "status") == 0)
    {
        // Вывод текущего состояния светодиода LD3 и режима мигания.
        sprintf(reply,
                "LED3=%s, mode=%s, period=%lu ms\r\n",
                led3_state ? "ON" : "OFF",
                blink_enabled ? "blink" : "static",
                (unsigned long)blink_period_ms);
    }
    else if (strcmp(cmd, "u2_on") == 0)
    {
        // Включение потока «тиков» по USART2 (раз в 1 секунду).
        usart2_stream_enabled = 1;
        strcpy(reply, "OK\r\n");
    }
    else if (strcmp(cmd, "u2_off") == 0)
    {
        // Выключение потока «тиков».
        usart2_stream_enabled = 0;
        strcpy(reply, "OK\r\n");
    }
    else if (strcmp(cmd, "u3_on") == 0)
    {
        // Включение Modbus‑линка и логирования.
        usart3_link_enabled = 1;
        usart3_log_enabled  = 1;

        // Подстраховка: гарантируется, что приём по USART3 активен.
        HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);

        strcpy(reply, "USART3(Modbus) link: ON, log: ON\r\n");
    }
    else if (strcmp(cmd, "u3_off") == 0)
    {
        // Выключение Modbus‑линка и логирования в консоль.
        usart3_link_enabled = 0;
        usart3_log_enabled  = 0;
        strcpy(reply, "USART3(Modbus) link: OFF, log: OFF\r\n");
    }
    else if (cmd[0] == '\0')
    {
        // Пустая строка (например, нажали Enter без команды) — ничего не отвечать.
        reply[0] = '\0';
    }
    else
    {
        // Неизвестная команда.
        strcpy(reply, "ERROR\r\n");
    }

    // Если сформирован ответ — отправить его в консоль.
    if (reply[0] != '\0')
        usart_send_str(reply);
}

// ================= ГЛАВНАЯ ЗАДАЧА USART =================

/**
 * @brief  Главная периодическая задача, обслуживающая USART‑функционал.
 *
 * Должна вызываться из основного цикла программы (while(1)).
 *
 * Внутри:
 *   1) Периодический вывод тиков по USART2 (если включен u2_on).
 *   2) Обслуживание мигания LD3.
 *   3) Обработка флага нажатия кнопки (button_pressed_flag) с антидребезгом.
 *   4) Снятие вспышки с LD5 и LD4 после истечения заданного интервала.
 *   5) Периодический Modbus‑опрос по USART3 (если включен u3_on).
 *   6) Обслуживание стека Modbus‑мастера (таймауты и т.п.).
 */
void USART_Task(void)
{
    uint32_t now = HAL_GetTick();

    // 1) Периодическая отправка «тиков» по USART2 (HAL_GetTick в мс).
    if (usart2_stream_enabled && (now - usart_ts >= 1000))
    {
        usart_ts = now;
        char buf[32];
        sprintf(buf, "%lu\r\n", (unsigned long)HAL_GetTick());
        usart_send_str(buf);
    }

    // 2) Обслуживание режима мигания LD3.
    USART_BlinkTask();

    // 3) Обработка кнопки (флаг выставляется в другом модуле my_file_LED.c).
    //    Здесь только антидребезг и заготовка под будущие действия.
    if (button_pressed_flag)
    {
        button_pressed_flag = 0;
        if ((now - button_last_ts) >= button_debounce_ms)
        {
            button_last_ts = now;

            // При нажатии кнопки можно, например, инициировать Modbus‑запрос,
            // сменить режим опроса и т.п. Пока оставлено пустым как «hook».
            // Пример:
            //   ModbusMaster_ReadHoldingRegs(0x01, 0x0000, 2);
        }
    }

    // 4) Отключение LD5 после окончания времени вспышки.
    if (ld5_rx_flash_active && (int32_t)(now - ld5_rx_flash_deadline) >= 0)
    {
        HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
        ld5_rx_flash_active = 0;
    }

    // 5) Отключение LD4 после окончания времени вспышки.
    if (ld4_tx_flash_active && (int32_t)(now - ld4_tx_flash_deadline) >= 0)
    {
        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
        ld4_tx_flash_active = 0;
    }

    // 6) Периодический Modbus‑опрос по USART3.
    //    Здесь мастер раз в секунду шлёт запрос ReadHoldingRegs(0x01, 0, 2).
    if (usart3_link_enabled && (now - mb_ts >= 1000))
    {
        mb_ts = now;

        // Пример транзакции: чтение двух holding‑регистров начиная с 0 у slave 0x01.
        int r = ModbusMaster_ReadHoldingRegs(0x01, 0x0000, 2);

        // Если старт запроса не удался (мастер занят или некорректный параметр),
        // и лог включён — вывести сообщение об ошибке.
        if (r != 0 && usart3_log_enabled)
        {
            char buf[64];
            sprintf(buf, "MB: request failed to start, err=%d\r\n", r);
            usart_send_str(buf);
        }
    }

    // 7) Обслуживание стека Modbus‑мастера (контроль таймаута ответа и др.).
    ModbusMaster_Task();
}

// ================= USART2: старт консоли и приём строк =================

/**
 * @brief  Запускает приём данных по USART2 в режиме ReceiveToIdle.
 *
 * Используется механизм HAL_UARTEx_ReceiveToIdle_IT:
 *   - HAL копит принятые байты в input_buffer;
 *   - при «тишине» на линии (idle) или заполнении буфера вызывает
 *     HAL_UARTEx_RxEventCallback(), где дальнейший разбор и происходит.
 */
void USART2_ConsoleStart(void)
{
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}

/**
 * @brief  Обработчик события приёма данных до idle по USART2.
 *
 * Вызывается HAL'ом, когда появилось «окно тишины» или буфер input_buffer заполнен.
 * Здесь модуль по байтам разбирает полученный блок, формирует строки
 * (разделённые символами '\r' или '\n') и отправляет их в USART_CommandHandler().
 *
 * @param huart  Указатель на дескриптор UART (ожидается &huart2).
 * @param Size   Количество байт, принятых в input_buffer.
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart != &huart2) return;

    for (uint16_t i = 0; i < Size; i++)
    {
        uint8_t ch = input_buffer[i];

        if (ch == '\r' || ch == '\n')
        {
            // Завершение строки. Если накоплено что‑то осмысленное — передать в парсер.
            if (rx_pos > 0)
            {
                // Защита от выхода за границу буфера.
                if (rx_pos >= RX_LINE_BUF_SIZE)
                    rx_pos = RX_LINE_BUF_SIZE - 1;

                rx_line[rx_pos] = '\0';  // превращает в ASCIIZ‑строку
                USART_CommandHandler((uint8_t*)rx_line, rx_pos);
                rx_pos = 0;
            }
        }
        else
        {
            // Накопление символов строки до перевода строки.
            if (rx_pos < RX_LINE_BUF_SIZE - 1)
                rx_line[rx_pos++] = (char)ch;
            else
                // Переполнение буфера строки — сброс накопленного.
                rx_pos = 0;
        }
    }

    // Перезапуск приёма данных по USART2 после обработки блока.
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}

// ================= USART3: приём байтов Modbus =================

/**
 * @brief  Универсальный коллбэк HAL по завершению приёма одного байта (UART RX).
 *
 * В данном проекте он используется для USART3, который служит транспортом
 * для Modbus RTU. Каждый принятый байт кладётся в глобальную переменную
 * usart3_rx_byte, после чего передаётся в стек Modbus‑мастера через
 * ModbusMaster_OnByte().
 *
 * После обработки байта приём снова перезапускается, обеспечивая
 * непрерывный поток (ring‑style).
 *
 * USART2 здесь не затрагивается, т.к. для него используется другой механизм
 * (ReceiveToIdle + HAL_UARTEx_RxEventCallback).
 *
 * @param huart  Указатель на дескриптор UART, вызвавший коллбэк.
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3)
    {
        // Один байт пришёл по USART3 — отдать стеку Modbus для разбора.
        ModbusMaster_OnByte(usart3_rx_byte);

        // Снова запустить приём ещё одного байта.
        HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
    }

    // USART2 не обрабатывается здесь — он работает через RxEventCallback.
}

// ================= Modbus коллбэки (логирование в консоль) =================

/**
 * @brief  Пользовательская реализация коллбэка успешного чтения регистров.
 *
 * Эта функция переопределяет weak‑реализацию из my_modbus_master.c.
 * Стек Modbus вызывает её, когда успешно получен и разобран ответ
 * на ReadHoldingRegisters (0x03).
 *
 * Здесь реализовано только логирование в консоль USART2, если включён
 * флаг usart3_log_enabled.
 *
 * @param slaveAddr  Адрес slave, от которого пришёл ответ.
 * @param startReg   Начальный адрес регистра, запрошенный мастером.
 * @param regsCount  Количество принятых регистров.
 * @param regs       Указатель на массив значений регистров.
 */
void ModbusMaster_OnReadHoldingRegsOk(uint8_t slaveAddr,
                                      uint16_t startReg,
                                      uint16_t regsCount,
                                      const uint16_t *regs)
{
    if (!usart3_log_enabled)
        return;

    char buf[128];

    // Заголовочная строка с краткой информацией о транзакции.
    sprintf(buf,
            "MB OK: slave=%u start=%u count=%u\r\n",
            (unsigned)slaveAddr,
            (unsigned)startReg,
            (unsigned)regsCount);
    usart_send_str(buf);

    // Подробный вывод каждого регистра по одному на строку.
    for (uint16_t i = 0; i < regsCount; i++)
    {
        sprintf(buf,
                "  R[%u] = %u (0x%04X)\r\n",
                (unsigned)(startReg + i),
                (unsigned)regs[i],
                (unsigned)regs[i]);
        usart_send_str(buf);
    }
}

/**
 * @brief  Пользовательская реализация коллбэка ошибки Modbus‑операции.
 *
 * Переопределяет weak‑реализацию из my_modbus_master.c.
 * Вызывается стеком Modbus в случае:
 *   - таймаута ожидания ответа (код 0xE0),
 *   - ошибок формата/длины/CRC (0xE1..0xE8),
 *   - или получения исключения от slave (Modbus exception код 0x01..0x7F).
 *
 * В данном проекте функция просто логирует событие в консоль USART2
 * (если включён флаг usart3_log_enabled).
 *
 * @param slaveAddr  Адрес slave, к которому был обращён запрос.
 * @param errorCode  Код ошибки или exception‑код.
 */
void ModbusMaster_OnReadHoldingRegsError(uint8_t slaveAddr,
                                         uint8_t errorCode)
{
    if (!usart3_log_enabled)
        return;

    char buf[64];
    sprintf(buf,
            "MB ERR: slave=%u err=0x%02X\r\n",
            (unsigned)slaveAddr,
            (unsigned)errorCode);
    usart_send_str(buf);
}
