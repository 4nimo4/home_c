/*
 * Проект: STM32F407 Discovery <-> ПК (FTDI, USART2) и Arduino UNO R4 WiFi (USART3)
 *
 * Назначение:
 *   - USART2 (PA2/PA3)  → консоль ПК через USB-UART адаптер (FTDI FT232R).
 *   - USART3 (PD8/PB11) → линк с Arduino UNO R4 WiFi (Serial1, пины 0/1).
 *   - Управление светодиодами STM32 (LD3/LD4/LD5/LD6) и матрицей UNO R4
 *     через простые текстовые команды.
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
 *       on/off/toggle/blink/speed/status/u2_on/u2_off/u3_on/u3_off/A/a/B/b/S/help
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
 *   PD8 (USART3_TX)   -->   pin 0 (RX1)
 *   PB11(USART3_RX)   <--   pin 1 (TX1)
 *   GND                 --  GND  (общий ground STM32+Arduino)
 *
 *   В CubeMX:
 *     - Включить USART3, выбрать пины PD8 (TX), PB11 (RX).
 *     - Настройки: 115200, 8N1.
 *
 *   На Arduino UNO R4 WiFi:
 *     - В скетче использовать Serial1.begin(115200).
 *     - Матрица Arduino_LED_Matrix отображает:
 *         - RX‑точку (приём от STM32),
 *         - TX‑точку (передача к STM32),
 *         - WORK‑точку (рабочий LED, управляется командами A/a/B/b).
 *
 * ---------------------------------------------------------
 * 3. Логика команд и обмена
 * ---------------------------------------------------------
 *
 *   USART2 (консоль ПК):
 *     - "help"     — выводит список всех доступных команд.
 *     - "on/off"   — жёстко включить/выключить LD3.
 *     - "toggle"   — переключить LD3.
 *     - "blink"    — включить режим мигания LD3.
 *     - "speed=N"  — задать период мигания (50..5000 мс).
 *     - "status"   — показать текущее состояние LD3 и режим мигания.
 *     - "u2_on/u2_off" — включить/выключить поток «тиков» по USART2 (раз в 1 с).
 *     - "u3_on/u3_off" — включить/выключить лог по USART3 (логи в терминал по UART2).
 *
 *   USART3 (STM32 <-> Arduino UNO R4 WiFi):
 *     - "A" → STM32 включает LD6 (WORK_STM32 = ON) и шлёт 'A' на Arduino.
 *     - "a" → STM32 выключает LD6 (WORK_STM32 = OFF) и шлёт 'a'.
 *     - "B" → STM32 шлёт 'B' на Arduino (WORK_ARD = ON, без обратного ответа).
 *     - "b" → STM32 шлёт 'b' (WORK_ARD = OFF).
 *     - "S" → STM32 шлёт 'S', а сам печатает сводный статус STM32+Arduino.
 *
 *   Дополнительно:
 *     - Нажатие кнопки на STM32 (обработчик в my_file_LED.c) выставляет
 *       флаг button_pressed_flag. В USART_Task() это приводит к отправке
 *       'B'/'b' попеременно на Arduino по USART3.
 *     - LD5 на STM32 кратко мигает при приёме любой корректной команды по USART2.
 *     - LD4 кратко мигает при отправке байта по USART3.
 *
 * Файлы:
 *   - my_file_USART.h / my_file_USART.c — логика USART2/USART3, парсер команд,
 *     задачи мигания и логов.
 *   - my_file_LED.h / my_file_LED.c     — обработка кнопки и базовое
 *     управление светодиодами STM32.
 */

#include "my_file_USART.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"
#include "my_file_LED.h"      // чтобы видеть button_pressed_flag

#define RX_LINE_BUF_SIZE 128  // размер буфера одной командной строки

// Дескрипторы UART объявлены в main.c, здесь мы просто говорим, что они существуют
extern UART_HandleTypeDef huart2;   // USART2 — консоль к ПК
extern UART_HandleTypeDef huart3;   // USART3 — линк к Arduino

// ================= ВНУТРЕННИЕ ПЕРЕМЕННЫЕ (статические) =================

// Буфер для приёма одной командной строки по USART2 (консоль)
static char    rx_line[RX_LINE_BUF_SIZE];
static uint16_t rx_pos = 0;          // текущая позиция в rx_line

// Внутреннее состояние вспышки LD5 при приёме команды по USART2
static uint8_t  ld5_rx_flash_active   = 0;  // сейчас LD5 горит?
static uint32_t ld5_rx_flash_deadline = 0;  // когда нужно погасить LD5
#define LD5_FLASH_TIME_MS 50u               // длительность вспышки, мс

// Внутреннее состояние вспышки LD4 при передаче по USART3
static uint8_t  ld4_tx_flash_active   = 0;  // сейчас LD4 горит?
static uint32_t ld4_tx_flash_deadline = 0;  // когда нужно погасить LD4
#define LD4_FLASH_TIME_MS 30                // длительность вспышки, мс

// Текст справки по командам (одна большая C‑строка)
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
    "  u3_on     - start link on USART3 (STM32 <-> Arduino)\r\n"
    "  u3_off    - stop  link on USART3\r\n"
    "  A         - send 'A' to Arduino: WORK LED ON, reply 'ARD: WORK=ON'\r\n"
    "  a         - send 'a' to Arduino: WORK LED OFF, reply 'ARD: WORK=OFF'\r\n"
    "  B         - send 'B' to Arduino (WORK=ON, no reply)\r\n"
    "  b         - send 'b' to Arduino (WORK=OFF, no reply)\r\n"
    "  S         - send 'S' to Arduino (request WORK status)\r\n"
    "  help      - this help\r\n";

// STM32: состояние «рабочего» синего светодиода (LD6, WORK_STM32)
static uint8_t work_stm_state  = 0;  // 0=OFF, 1=ON

// Состояние рабочего светодиода на Arduino (WORK_ARD, управляем B/b)
static uint8_t work_ard_state = 0;   // 0 = OFF, 1 = ON

// Разрешена ли периодическая отправка "тика" по USART2 (каждую секунду)
static uint8_t usart2_stream_enabled = 0;   // 0 = выкл, 1 = вкл

// Флаг: активен ли сейчас линк с Arduino по USART3 (мы его почти не используем)
static uint8_t usart3_link_enabled = 0;

// Буфер для приёма 1 байта от Arduino по USART3 (через прерывание)
static uint8_t usart3_rx_byte = 0;

// Буфер приёма консоли (USART2, ReceiveToIdle_IT)
static uint8_t input_buffer[100] = {0};

// Период мигания светодиода LD3 в режиме blink, мс.
// По умолчанию 500 мс (два раза в секунду).
static uint32_t blink_period_ms = 500;

// Флаг: включено ли логирование по USART3 в консоль (через USART2)
static uint8_t usart3_log_enabled = 0;  // 0 = логи выключены, 1 = включены

// Флаг, включен ли режим мигания LD3.
// 0  - светодиод управляется только командами on/off/toggle (статический режим)
// 1  - светодиод мигает сам по себе с периодом blink_period_ms
static uint8_t  blink_enabled   = 0;

// Время (в миллисекундах) последнего переключения LD3 в режиме blink.
// Сравниваем с HAL_GetTick() в USART_BlinkTask().
static uint32_t blink_ts        = 0;

// Логическое состояние LD3, чтобы всегда знать, что на нём сейчас:
// 0 - OFF (светодиод погашен)
// 1 - ON  (горит)
static uint8_t  led3_state      = 0;

// Время последней отправки служебного сообщения по USART2 (HAL_GetTick()).
// Нужен, чтобы раз в секунду слать "тик" в терминал при u2_on.
static uint32_t usart_ts        = 0;

// Защита от дребезга кнопки (минимальный интервал между срабатываниями), мс
static uint32_t button_debounce_ms = 150;
static uint32_t button_last_ts     = 0;


// ================= ВНУТРЕННИЕ ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ =================

// Инициализация логики USART (запуск приёма и линку с Arduino)
void USART_Init(void)
{
    // Старт приёма консоли (USART2) методом ReceiveToIdle
    USART2_ConsoleStart();

    // Старт линка с Arduino (USART3): принимаем по 1 байту в прерывании
    usart3_link_enabled = 1;
    HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);

    // По умолчанию логи по USART3 выключены
    usart3_log_enabled = 0;
}

// Отправка C‑строки по UART2 (консоль).
// Без DMA, в простом блокирующем режиме.
static void usart_send_str(const char *s)
{
    HAL_UART_Transmit(&huart2, (uint8_t*)s, strlen(s), 100);
}

// Запуск линка с Arduino: начинаем приём по 1 байту на USART3
void USART3_LinkStart(void)
{
    usart3_link_enabled = 1;
    HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
}

// Остановка линка (сейчас почти не используется, но оставлено для совместимости)
void USART3_LinkStop(void)
{
    usart3_link_enabled = 0;  // флаг, сам UART не выключаем
}

// Отправка одного байта на Arduino по USART3
void USART3_SendByte(uint8_t b)
{
    // Вспышка TX‑LED (LD4) перед передачей: зажигаем LD4
    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);

    // Запускаем «таймер» вспышки LD4
    ld4_tx_flash_active   = 1;
    ld4_tx_flash_deadline = HAL_GetTick() + LD4_FLASH_TIME_MS;

    // Отправляем байт в блокирующем режиме
    HAL_StatusTypeDef st = HAL_UART_Transmit(&huart3, &b, 1, 100);
    (void)st;  // пока не анализируем статус

    // ВАЖНО: здесь LD4 не гасим — это делает код в USART_Task() по таймеру
}

// Локальная задача мигания LD3 в режиме blink.
// Вызывается из USART_Task().
static void USART_BlinkTask(void)
{
    // Проверяем два условия:
    // 1) blink_enabled == 1 → режим мигания включён;
    // 2) с момента последнего переключения прошло не меньше blink_period_ms.
    if (blink_enabled && (HAL_GetTick() - blink_ts >= blink_period_ms))
    {
        // Запоминаем момент времени, когда переключили светодиод
        blink_ts = HAL_GetTick();

        // Переключаем состояние LD3 (если горел — гасим, если был погашен — зажигаем)
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);

        // Обновляем логическую переменную состояния,
        // чтобы команды status и др. знали, что сейчас на LD3
        led3_state = !led3_state;
    }
}


// ================= ОБРАБОТЧИК ПРИНЯТЫХ КОМАНД (USART2) =================
//
// Сюда приходит уже подготовленная строка-команда (без \r\n, с нулём в конце).
// Функция ничего не знает про прерывания: её просто вызывает колбэк UART’а.
//
void USART_CommandHandler(uint8_t *buf, uint16_t size)
{
    (void)size;  // размер не нужен, работаем как с обычной C‑строкой

    const char *cmd = (char*)buf;        // удобнее работать как с const char*
    char reply[256] = {0};               // буфер для ответа (OK/ERROR/help/status)

    // Краткая вспышка LD5 при каждом принятом пакете по USART2
    HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_SET);
    ld5_rx_flash_active   = 1;
    ld5_rx_flash_deadline = HAL_GetTick() + LD5_FLASH_TIME_MS;

    // === Разбор команд ===

    // Команда "on" — включить LD3 и отключить режим blink
    if (strcmp(cmd, "on") == 0)
    {
        blink_enabled = 0;   // режим мигания больше не нужен, управляем вручную
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET);
        led3_state = 1;      // запоминаем: светодиод сейчас включен
        strcpy(reply, "OK\r\n");
    }

    // Команда "off" — выключить LD3 и отключить blink
    else if (strcmp(cmd, "off") == 0)
    {
        blink_enabled = 0;
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_RESET);
        led3_state = 0;      // светодиод погашен
        strcpy(reply, "OK\r\n");
    }

    // Команда "blink" — включить мигание LD3 с текущим периодом
    else if (strcmp(cmd, "blink") == 0)
    {
        blink_enabled = 1;   // включаем режим мигания
        // само мигание происходит в USART_BlinkTask()
        strcpy(reply, "OK\r\n");
    }

    // Команда "speed=N" — задать период мигания в миллисекундах
    else if (strncmp(cmd, "speed=", 6) == 0)
    {
        // Берем число после "speed="
        int val = atoi(cmd + 6);

        // Ограничиваем разумным диапазоном 50..5000 мс,
        // чтобы случайно не поставить 0 или слишком большой период.
        if (val >= 50 && val <= 5000)
        {
            blink_period_ms = (uint32_t)val;
            strcpy(reply, "OK\r\n");
        }
        else
        {
            // Число вне диапазона — считаем ошибкой параметров
            strcpy(reply, "ERROR\r\n");
        }
    }

    // Команда "toggle" — переворачивает состояние LD3 и отключает blink
    else if (strcmp(cmd, "toggle") == 0)
    {
        blink_enabled = 0;   // ручное управление, мигание больше не нужно
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
        led3_state = !led3_state;   // меняем логическое состояние
        strcpy(reply, "OK\r\n");
    }

    // Команда "help" — печатаем список всех доступных команд
    else if (strcmp(cmd, "help") == 0)
    {
        // help_text уже готов, просто отправляем его напрямую
        usart_send_str(help_text);
        reply[0] = '\0';   // чтобы ниже не слать ещё что‑то из reply
    }

    // Команда "status" — вывод текущего состояния светодиода и режима
    else if (strcmp(cmd, "status") == 0)
    {
        // Формируем строку вида:
        // LED3=ON, mode=blink, period=500 ms
        sprintf(reply,
                "LED3=%s, mode=%s, period=%lu ms\r\n",
                led3_state ? "ON" : "OFF",
                blink_enabled ? "blink" : "static",
                (unsigned long)blink_period_ms);
    }

    // Команда "u2_on" — включить поток тиков по USART2
    else if (strcmp(cmd, "u2_on") == 0)
    {
        usart2_stream_enabled = 1;
        strcpy(reply, "OK\r\n");
    }

    // Команда "u2_off" — выключить поток тиков по USART2
    else if (strcmp(cmd, "u2_off") == 0)
    {
        usart2_stream_enabled = 0;
        strcpy(reply, "OK\r\n");
    }

    // Команда "u3_on" — включить логирование по USART3
    else if (strcmp(cmd, "u3_on") == 0)
    {
        usart3_log_enabled = 1;
        strcpy(reply, "USART3 log: ON\r\n");
    }

    // Команда "u3_off" — выключить логирование по USART3
    else if (strcmp(cmd, "u3_off") == 0)
    {
        usart3_log_enabled = 0;
        strcpy(reply, "USART3 log: OFF\r\n");
    }

    // Команда "A" — включить синий LED STM32 (WORK_STM32 = ON) и сообщить Arduino
    else if (strcmp(cmd, "A") == 0)
    {
        HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
        work_stm_state = 1;

        // Сообщаем Arduino о новом состоянии STM32
        if (usart3_link_enabled)
        {
            USART3_SendByte('A');
        }

        strcpy(reply, "Terminal->'A'-> STM32: 'A': Led WORK_STM32 = ON\r\n");
    }

    // Команда "a" — выключить синий LED STM32 (WORK_STM32 = OFF) и сообщить Arduino
    else if (strcmp(cmd, "a") == 0)
    {
        HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);
        work_stm_state = 0;

        // Сообщаем Arduino о новом состоянии STM32
        if (usart3_link_enabled)
        {
            USART3_SendByte('a');
        }

        strcpy(reply, "Terminal->'a'-> STM32: 'a': Led WORK_STM32 = OFF\r\n");
    }

    // Команда "B" — включить WORK на Arduino (WORK_ARD = ON)
    else if (strcmp(cmd, "B") == 0)
    {
        if (usart3_link_enabled)      // можно убрать if, если линк всегда активен
        {
            USART3_SendByte('B');
            work_ard_state = 1;      // запоминаем состояние WORK_ARD

            strcpy(reply,
                   "Terminal->'B'-> ARD: 'B': Led WORK_ARD = ON\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "b" — выключить WORK на Arduino (WORK_ARD = OFF)
    else if (strcmp(cmd, "b") == 0)
    {
        if (usart3_link_enabled)
        {
            USART3_SendByte('b');
            work_ard_state = 0;      // запоминаем состояние WORK_ARD

            strcpy(reply,
                   "Terminal->'b'-> ARD: 'b': Led WORK_ARD = OFF\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "S" — запрос статуса у Arduino + сводка по STM32
    else if (strcmp(cmd, "S") == 0)
    {
        // Берём состояние ARDUINO из нашей переменной
        const char *ard_state = work_ard_state ? "ON" : "OFF";

        // Состояние синего светодиода STM32 (WORK_STM32 = LD6) считываем с ножки
        GPIO_PinState st = HAL_GPIO_ReadPin(LD6_GPIO_Port, LD6_Pin);
        const char *stm_state = (st == GPIO_PIN_SET) ? "ON" : "OFF";

        // Формируем сводку
        sprintf(reply,
                "Terminal->'S': ARD:Led WORK_ARD=%s, STM32:Led WORK_STM32=%s, "
                "mode=%s, period=%lu ms\r\n",
                ard_state,
                stm_state,
                blink_enabled ? "blink" : "static",
                (unsigned long)blink_period_ms);
    }

    // Пустая строка (например, пользователь просто нажал Enter) — ничего не отвечаем
    else if (cmd[0] == '\0')
    {
        reply[0] = '\0';     // первый символ = 0 → считаем, что ответа нет
    }

    // Любая неизвестная команда — считается ошибкой
    else
    {
        strcpy(reply, "ERROR\r\n");
    }

    // Если в reply что-то записали (не пустая строка) — отправляем ответ в терминал
    if (reply[0] != '\0')
    {
        usart_send_str(reply);
    }
}


// ================= ГЛАВНАЯ ЗАДАЧА USART =================
//
// Вызываем её из main() в каждом проходе while(1).
// Здесь делаем:
//   1) Раз в 1 секунду отправить текущее значение HAL_GetTick() (если u2_on).
//   2) Обновить состояние мигающего светодиода LD3 в режиме blink.
//   3) Обработать нажатие кнопки и, при необходимости, слать 'B' / 'b' по USART3.
//   4) Погасить LD5 после короткой вспышки при приёме команды.
//   5) Погасить LD4 после вспышки при передаче.
//
void USART_Task(void)
{
    // --- 1. Периодическая отправка счётчика времени по USART2 (если разрешено) ---
    if (usart2_stream_enabled && (HAL_GetTick() - usart_ts >= 1000))
    {
        usart_ts = HAL_GetTick();

        char buf[32];
        sprintf(buf, "%lu\r\n", HAL_GetTick());
        usart_send_str(buf);
    }

    // --- 2. Мигание LD3 в режиме blink ---
    USART_BlinkTask();

    // --- 3. Проверяем нажатие кнопки и, при необходимости, шлём 'B' / 'b' по USART3 ---
    if (button_pressed_flag)
    {
        button_pressed_flag = 0;   // сбрасываем флаг — нажатие обработано

        uint32_t now = HAL_GetTick();
        // Простейшая защита от дребезга: не чаще, чем раз в button_debounce_ms
        if ((uint32_t)(now - button_last_ts) < button_debounce_ms)
            return;
        button_last_ts = now;

        uint8_t ch;

        if (work_ard_state == 0)
        {
            // На Arduino считаем LED сейчас ВЫКЛ → включаем (шлём 'B')
            ch = 'B';
            work_ard_state = 1;
        }
        else
        {
            // На Arduino считаем LED сейчас ВКЛ → выключаем (шлём 'b')
            ch = 'b';
            work_ard_state = 0;
        }

        // Отправляем байт на Arduino
        USART3_SendByte(ch);

        // Лог только при включённом u3_on (usart3_log_enabled)
        if (usart3_log_enabled)
        {
            char logbuf[64];
            if (ch == 'B')
                sprintf(logbuf, "STM32 Button->ARD: 'B': Led WORK_ARD = ON\r\n");
            else
                sprintf(logbuf, "STM32 Button->ARD: 'b': Led WORK_ARD = OFF\r\n");
            usart_send_str(logbuf);
        }
    }

    // --- 4. Погасить LD5 после вспышки при приёме команды (USART2) ---
    if (ld5_rx_flash_active)
    {
        if ((int32_t)(HAL_GetTick() - ld5_rx_flash_deadline) >= 0)
        {
            HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
            ld5_rx_flash_active = 0;
        }
    }

    // --- 5. Погасить LD4 после вспышки при передаче по USART3 ---
    // Если светодиод уже горит, ждём необходимое время и гасим.
    if (ld4_tx_flash_active)
    {
        if ((int32_t)(HAL_GetTick() - ld4_tx_flash_deadline) >= 0)
        {
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
            ld4_tx_flash_active = 0;
        }
    }
}

// Запуск консольного приёма по USART2 в режиме ReceiveToIdle
void USART2_ConsoleStart(void)
{
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}

// Callback USART2 (ReceiveToIdle)
// Срабатывает, когда по UART2 пришли данные и наступил idle.
// Здесь режем поток байтов на строки по '\r'/'\n' и передаём в CommandHandler().
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart != &huart2) return;

    // Разбираем принятые байты по одному
    for (uint16_t i = 0; i < Size; i++)
    {
        uint8_t ch = input_buffer[i];

        if (ch == '\r' || ch == '\n')
        {
            // Конец строки
            if (rx_pos > 0)
            {
                if (rx_pos >= RX_LINE_BUF_SIZE)
                    rx_pos = RX_LINE_BUF_SIZE - 1;

                rx_line[rx_pos] = '\0';   // превращаем в C‑строку
                USART_CommandHandler((uint8_t*)rx_line, rx_pos);
                rx_pos = 0;               // готовим буфер под следующую строку
            }
            // если rx_pos == 0 — это просто пустая строка/двойной Enter, игнорируем
        }
        else
        {
            // Обычный символ — копируем в буфер, если есть место
            if (rx_pos < RX_LINE_BUF_SIZE - 1)
            {
                rx_line[rx_pos++] = (char)ch;
            }
            else
            {
                // Переполнение — можно просто обнулить текущую строку
                rx_pos = 0;
            }
        }
    }

    // Снова запускаем приём на весь буфер
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}

// Callback USART3: приём по 1 байту с USART3 (Arduino).
// Тут мы реагируем на 'A'/'a' (управление LD6) и можем логировать
// управляющие байты 'B','b','S' при включённом u3_on.
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3)
    {
        char logbuf[96];

        // 1) Управление светодиодами STM32 ВСЕГДА (независимо от u3_on/u3_off)
        switch (usart3_rx_byte)
        {
        case 'A':
            // Arduino сообщает: WORK_STM32 = ON
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
            work_stm_state = 1;

            if (usart3_log_enabled)
            {
                sprintf(logbuf,
                        "ARD Button->STM32: 'A': Led WORK_STM32 = ON (0x%02X)\r\n",
                        usart3_rx_byte);
                usart_send_str(logbuf);
            }
            break;

        case 'a':
            // Arduino сообщает: WORK_STM32 = OFF
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);
            work_stm_state = 0;

            if (usart3_log_enabled)
            {
                sprintf(logbuf,
                        "ARD Button->STM32: 'a': Led WORK_STM32 = OFF (0x%02X)\r\n",
                        usart3_rx_byte);
                usart_send_str(logbuf);
            }
            break;

        case 'B':
        case 'b':
        case 'S':
            // Управляющие байты, которые пока только логируем при включённом u3_on
            if (usart3_log_enabled)
            {
                sprintf(logbuf,
                        "ARD->STM32 CTRL: '%c' (0x%02X)\r\n",
                        usart3_rx_byte, usart3_rx_byte);
                usart_send_str(logbuf);
            }
            break;

        default:
            // Остальные символы нам не интересны — просто игнорируем
            break;
        }

        // 2) Всегда заново запускаем приём по USART3 на 1 байт
        HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
    }
}


