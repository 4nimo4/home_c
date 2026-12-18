/*
 * Проект: STM32F407 Discovery <-> ПК (FTDI, USART2) и Arduino UNO R4 WiFi (USART3 + CRC16)
 *
 * Назначение:
 *   - USART2 (PA2/PA3)  → консоль ПК через USB-UART адаптер (FTDI FT232R).
 *   - USART3 (PD8/PB11) → надёжный линк с Arduino UNO R4 WiFi (Serial1, пины 0/1)
 *                         с простейшим протоколом кадров и контролем целостности CRC16‑CCITT.
 *   - Управление светодиодами STM32 (LD3/LD4/LD5/LD6) и матрицей UNO R4
 *     через простые текстовые команды и бинарные кадры.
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
 *     - Открыть порт FTDI (например, moserial/minicom, PuTTY, TeraTerm)
 *       на 115200 8N1, без аппаратного контроля потока.
 *     - Через консоль доступны команды:
 *       on/off/toggle/blink/speed/status/
 *       u2_on/u2_off/u3_on/u3_off/
 *       A/a/B/b/S/
 *       crc_ok/crc_bad/help
 *
 * ------------------------------------------------------------
 * 2. Подключение STM32F407 Discovery к Arduino UNO R4 WiFi
 *    (USART3 -> Serial1 UNO R4, протокол с CRC16)
 * ------------------------------------------------------------
 *
 *   На Arduino UNO R4 WiFi:
 *     - Serial  = USB (к ПК, встроенный CDC).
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
 *     - Реализовать приём кадров вида [0x55][CMD][CRC_L][CRC_H],
 *       где CRC16‑CCITT считается по одному байту CMD.
 *     - При корректном CRC выполнять соответствующее действие
 *       (управление матрицей / лог / ответ).
 *
 * ---------------------------------------------------------
 * 3. Простой протокол STM32 <-> Arduino по USART3
 * ---------------------------------------------------------
 *
 * Формат кадра:
 *   [0] STX   = 0x55        — стартовый байт кадра.
 *   [1] CMD   — байт команды ('A','a','B','b','S', и т.п.).
 *   [2] CRC_L — младший байт CRC16‑CCITT от буфера { CMD }.
 *   [3] CRC_H — старший байт CRC16‑CCITT от буфера { CMD }.
 *
 * Проверка на стороне приёмника:
 *   - Накапливаем байты по состояниям:
 *       U3_RX_WAIT_STX  → ждём 0x55;
 *       U3_RX_WAIT_CMD  → читаем CMD;
 *       U3_RX_WAIT_CRC_L→ читаем CRC_L;
 *       U3_RX_WAIT_CRC_H→ читаем CRC_H, считаем CRC и сравниваем.
 *   - Если crc_rx == crc_calc → crc_ok = 1, выполняем команду.
 *   - Если CRC не совпал → crc_ok = 0, команда игнорируется,
 *     при включённом логе выводится сообщение "CRC FAIL".
 *
 * ---------------------------------------------------------
 * 4. Логика команд и обмена
 * ---------------------------------------------------------
 *
 *   USART2 (консоль ПК, текстовые команды):
 *     - "help"       — выводит список всех доступных команд.
 *     - "on/off"     — жёстко включить/выключить LD3.
 *     - "toggle"     — переключить LD3.
 *     - "blink"      — включить режим мигания LD3.
 *     - "speed=N"    — задать период мигания (50..5000 мс).
 *     - "status"     — показать текущее состояние LD3 и режим мигания.
 *     - "u2_on/u2_off" — включить/выключить поток «тиков» по USART2 (раз в 1 с).
 *     - "u3_on/u3_off" — включить/выключить линк и лог по USART3.
 *
 *   USART3 (STM32 <-> Arduino, бинарные кадры с CRC):
 *     - "A"       → STM32 включает LD6 (WORK_STM32 = ON) и шлёт кадр CMD='A'.
 *     - "a"       → STM32 выключает LD6 (WORK_STM32 = OFF) и шлёт кадр CMD='a'.
 *     - "B"/"b"   → STM32 шлёт кадр 'B'/'b' (управление WORK_ARD на Arduino).
 *     - "S"       → STM32 шлёт 'S' (запрос статуса, логика на Arduino).
 *     - "crc_ok"  → STM32 шлёт тестовый кадр 'A' с верным CRC (ожидаем CRC OK).
 *     - "crc_bad" → STM32 шлёт тестовый кадр 'A' с намеренно битым CRC
 *                   (ожидаем CRC FAIL на приёме).
 *
 *   Дополнительно:
 *     - Нажатие кнопки на STM32 (обработчик в my_file_LED.c) устанавливает
 *       флаг button_pressed_flag. В USART_Task() это приводит к отправке
 *       'B'/'b' с CRC по USART3 попеременно (вкл/выкл WORK_ARD).
 *     - LD5 на STM32 кратко мигает при приёме любой корректной строки‑команды
 *       по USART2 (индикация активности консоли).
 *     - LD4 кратко мигает при отправке любого кадра по USART3 (индикация TX).
 *
 * Файлы:
 *   - my_file_USART.h / my_file_USART.c — логика USART2/USART3,
 *     парсер текстовых команд, протокол кадров с CRC16, задачи мигания и логов.
 *   - my_file_LED.h / my_file_LED.c     — обработка кнопки и базовое управление
 *     светодиодами STM32 (LD3/LD4/LD5/LD6).
 *   - my_file_CRC16.h / my_file_CRC16.c — реализация CRC16‑CCITT.
 */

#include "my_file_USART.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"
#include "my_file_LED.h"      // чтобы видеть button_pressed_flag
#include "my_file_CRC16.h"

#define RX_LINE_BUF_SIZE 128  // максимальная длина одной командной строки по USART2

// Дескрипторы UART объявлены в main.c, здесь просто говорим, что они существуют
extern UART_HandleTypeDef huart2;   // USART2 — консоль к ПК
extern UART_HandleTypeDef huart3;   // USART3 — линк к Arduino

// Отправка кадра с ИСПОРЧЕННЫМ CRC — для теста (вызывает CRC FAIL на приёме)
static void USART3_SendFrame_BadCrc(uint8_t cmd);

// ================= ВНУТРЕННИЕ ПЕРЕМЕННЫЕ (статические) =================

// Буфер для приёма одной командной строки по USART2
static char    rx_line[RX_LINE_BUF_SIZE];
static uint16_t rx_pos = 0;          // текущая позиция в rx_line

// Внутреннее состояние вспышки LD5 при приёме команды по USART2
static uint8_t  ld5_rx_flash_active   = 0;  // сейчас LD5 горит?
static uint32_t ld5_rx_flash_deadline = 0;  // момент, когда нужно погасить LD5
#define LD5_FLASH_TIME_MS 50u               // длительность вспышки, мс

// Внутреннее состояние вспышки LD4 при передаче по USART3
static uint8_t  ld4_tx_flash_active   = 0;  // сейчас LD4 горит?
static uint32_t ld4_tx_flash_deadline = 0;  // момент, когда нужно погасить LD4
#define LD4_FLASH_TIME_MS 30                // длительность вспышки, мс

// Текст справки по командам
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
    "  u3_on     - enable USART3 console commands and log (STM32 <-> Arduino)\r\n"
    "  u3_off    - disable USART3 console commands and log\r\n"
    "  A         - send 'A' to Arduino: WORK LED ON, reply 'ARD: WORK=ON'\r\n"
    "  a         - send 'a' to Arduino: WORK LED OFF, reply 'ARD: WORK=OFF'\r\n"
    "  B         - send 'B' to Arduino (WORK=ON, no reply)\r\n"
    "  b         - send 'b' to Arduino (WORK=OFF, no reply)\r\n"
    "  S         - send 'S' to Arduino (request WORK status)\r\n"
    "  crc_ok    - STM32->ARD: send TEST frame CMD='A' with GOOD CRC16\r\n"
    "  crc_bad   - STM32->ARD: send TEST frame CMD='A' with BAD  CRC16 (check CRC FAIL)\r\n"
    "  help      - this help\r\n";

// STM32: состояние "рабочего" синего светодиода (LD6, WORK_STM32)
static uint8_t work_stm_state  = 0;  // 0=OFF, 1=ON

// Состояние рабочего светодиода на Arduino (управляем через B/b)
static uint8_t work_ard_state = 0;   // 0 = OFF, 1 = ON

// Разрешена ли периодическая отправка "тика" по USART2
static uint8_t usart2_stream_enabled = 0;   // 0 = выкл, 1 = вкл

// Флаг: логический "линк" с Arduino по USART3 (консольные команды разрешены/нет)
static uint8_t usart3_link_enabled = 0;

// Буфер для приёма 1 байта от Arduino по USART3 (через прерывание)
static uint8_t usart3_rx_byte = 0;

// Состояние приёмника USART3 (кадры со стороны Arduino)
// Реализуем небольшой конечный автомат.
typedef enum {
    U3_RX_WAIT_STX,   // ждём стартовый байт 0x55
    U3_RX_WAIT_CMD,   // ждём байт команды
    U3_RX_WAIT_CRC_L, // ждём младший байт CRC
    U3_RX_WAIT_CRC_H  // ждём старший байт CRC
} U3_RxState;

static U3_RxState u3_rx_state = U3_RX_WAIT_STX; // текущее состояние приёмника
static uint8_t    u3_rx_cmd;                    // сохранённый CMD от Arduino
static uint8_t    u3_rx_crc_l;                  // временное хранение CRC_L

// Буфер приёма консоли (USART2, ReceiveToIdle)
static uint8_t input_buffer[100] = {0};

// Период мигания LD3 в режиме blink, мс.
static uint32_t blink_period_ms = 500;  // по умолчанию 500 мс

// Логирование по USART3 в терминал (через USART2)
static uint8_t usart3_log_enabled = 0;  // 0 = логов нет, 1 = логи включены

// Флаг, включен ли режим мигания LD3.
static uint8_t  blink_enabled   = 0;    // 0 = статический, 1 = мигание

// Время последнего переключения LD3 в режиме blink.
static uint32_t blink_ts        = 0;

// Логическое состояние LD3 (0 = OFF, 1 = ON).
static uint8_t  led3_state      = 0;

// Время последней отправки служебного сообщения по UART2 (тиков HAL_GetTick()).
static uint32_t usart_ts        = 0;

// Защита от дребезга кнопки (минимальный интервал между срабатываниями), мс.
static uint32_t button_debounce_ms = 150;
static uint32_t button_last_ts     = 0;


// ================= ВНУТРЕННИЕ ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ =================

// Инициализация подсистемы USART: консоль по USART2 и линк по USART3.
void USART_Init(void)
{
    // Старт приёма консоли (USART2, режим ReceiveToIdle)
    USART2_ConsoleStart();

    usart3_link_enabled = 0;   // линк по умолчанию OFF (команды заблокированы)
    usart3_log_enabled  = 0;   // лог OFF

    // Но приём по USART3 запускаем сразу — чтобы кадры от Arduino
    // (например, тесты CRC) всё равно разбирались.
    HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
}

// Отправка C‑строки по UART2 (консоль).
// Используем простой блокирующий режим (без DMA).
static void usart_send_str(const char *s)
{
    HAL_UART_Transmit(&huart2, (uint8_t*)s, strlen(s), 100);
}

// Запуск линка с Arduino: включаем флаг и гарантируем приём по USART3.
void USART3_LinkStart(void)
{
    usart3_link_enabled = 1;
    HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
}

// Остановка линка (сейчас только сбрасываем флаг, UART не выключаем).
void USART3_LinkStop(void)
{
    usart3_link_enabled = 0;
}

// Отправка кадра на Arduino по USART3: [0x55][CMD][CRC_L][CRC_H]
void USART3_SendFrame(uint8_t cmd)
{
    uint8_t frame[4];
    frame[0] = 0x55;      // STX
    frame[1] = cmd;       // команда

    // CRC16‑CCITT считаем только по байту CMD
    uint16_t crc = CRC16_CCITT(&frame[1], 1);
    frame[2] = (uint8_t)(crc & 0xFF);   // CRC_L
    frame[3] = (uint8_t)(crc >> 8);     // CRC_H

    // Вспышка TX‑LED (LD4) перед передачей
    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
    ld4_tx_flash_active   = 1;
    ld4_tx_flash_deadline = HAL_GetTick() + LD4_FLASH_TIME_MS;

    // Отправляем кадр целиком
    HAL_UART_Transmit(&huart3, frame, sizeof(frame), 100);
}

// Отправка кадра с ИСПОРЧЕННЫМ CRC — для теста (ожидаем CRC FAIL на приёме)
static void USART3_SendFrame_BadCrc(uint8_t cmd)
{
    uint8_t frame[4];
    frame[0] = 0x55;      // STX
    frame[1] = cmd;       // команда

    // Правильный CRC:
    uint16_t crc = CRC16_CCITT(&frame[1], 1);

    // Делаем CRC заведомо неправильным (например, инвертируем биты)
    crc = (uint16_t)~crc;

    frame[2] = (uint8_t)(crc & 0xFF);   // CRC_L (битый)
    frame[3] = (uint8_t)(crc >> 8);     // CRC_H (битый)

    // Вспышка TX‑LED (LD4), как в обычной отправке
    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET);
    ld4_tx_flash_active   = 1;
    ld4_tx_flash_deadline = HAL_GetTick() + LD4_FLASH_TIME_MS;

    HAL_UART_Transmit(&huart3, frame, sizeof(frame), 100);
}

// Локальная задача мигания LD3 в режиме blink.
// Вызывается из USART_Task().
static void USART_BlinkTask(void)
{
    // Условие: режим blink включен и прошёл заданный период
    if (blink_enabled && (HAL_GetTick() - blink_ts >= blink_period_ms))
    {
        // Запоминаем момент времени, когда переключили светодиод
        blink_ts = HAL_GetTick();

        // Переключаем состояние LD3
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);

        // Обновляем логическую переменную состояния
        led3_state = !led3_state;
    }
}


// ================= ОБРАБОТЧИК ПРИНЯТЫХ КОМАНД (USART2) =================
//
// Сюда приходит уже подготовленная строка-команда (без \r\n, с '\0' в конце).
// Функция не знает про прерывания: её вызывает HAL_UARTEx_RxEventCallback().
//
void USART_CommandHandler(uint8_t *buf, uint16_t size)
{
    (void)size;  // размер не нужен, работаем как с C‑строкой

    const char *cmd = (char*)buf;    // удобнее работать как с const char*
    char reply[256] = {0};           // буфер для ответа (OK/ERROR/help/status)

    // Краткая вспышка LD5 при каждом принятом пакете по USART2
    HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_SET);
    ld5_rx_flash_active   = 1;
    ld5_rx_flash_deadline = HAL_GetTick() + LD5_FLASH_TIME_MS;

    // === Разбор команд с консоли ===

    // Команда "on" — включить LD3 и отключить режим blink
    if (strcmp(cmd, "on") == 0)
    {
        blink_enabled = 0;
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET);
        led3_state = 1;
        strcpy(reply, "OK\r\n");
    }

    // Команда "off" — выключить LD3 и отключить blink
    else if (strcmp(cmd, "off") == 0)
    {
        blink_enabled = 0;
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_RESET);
        led3_state = 0;
        strcpy(reply, "OK\r\n");
    }

    // Команда "blink" — включить мигание LD3 с текущим периодом
    else if (strcmp(cmd, "blink") == 0)
    {
        blink_enabled = 1;
        strcpy(reply, "OK\r\n");
    }

    // Команда "speed=N" — задать период мигания LD3 в миллисекундах
    else if (strncmp(cmd, "speed=", 6) == 0)
    {
        int val = atoi(cmd + 6);

        // Ограничиваем диапазон 50..5000 мс
        if (val >= 50 && val <= 5000)
        {
            blink_period_ms = (uint32_t)val;
            strcpy(reply, "OK\r\n");
        }
        else
        {
            strcpy(reply, "ERROR\r\n");
        }
    }

    // Команда "toggle" — изменить состояние LD3 и отключить blink
    else if (strcmp(cmd, "toggle") == 0)
    {
        blink_enabled = 0;
        HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin);
        led3_state = !led3_state;
        strcpy(reply, "OK\r\n");
    }

    // Команда "help" — вывод списка всех доступных команд
    else if (strcmp(cmd, "help") == 0)
    {
        usart_send_str(help_text);
        reply[0] = '\0';    // чтобы ниже не посылать ещё что‑то
    }

    // Команда "status" — текущее состояние LD3 и режим мигания
    else if (strcmp(cmd, "status") == 0)
    {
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

    // Команда "u3_on" — включить линк и лог по USART3
    else if (strcmp(cmd, "u3_on") == 0)
    {
        usart3_link_enabled = 1;
        usart3_log_enabled  = 1;

        // гарантируем, что приём по USART3 запущен
        HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);

        strcpy(reply, "USART3 link: ON, log: ON\r\n");
    }

    // Команда "u3_off" — выключить линк и лог по USART3
    else if (strcmp(cmd, "u3_off") == 0)
    {
        usart3_link_enabled = 0;
        usart3_log_enabled  = 0;

        strcpy(reply, "USART3 link: OFF, log: OFF\r\n");
    }

    // Команда "crc_bad" — отправить кадр с намеренно неверным CRC
    else if (strcmp(cmd, "crc_bad") == 0)
    {
        if (usart3_link_enabled)
        {
            USART3_SendFrame_BadCrc('A');
            strcpy(reply,
                   "STM32: sent TEST frame CMD='A' with BAD CRC (expect CRC FAIL)\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "crc_ok" — отправить корректный кадр с правильным CRC
    else if (strcmp(cmd, "crc_ok") == 0)
    {
        if (usart3_link_enabled)
        {
            USART3_SendFrame('A');
            strcpy(reply,
                   "STM32: sent TEST frame CMD='A' with GOOD CRC\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "A" — включить синий LED STM32 и отправить кадр 'A'
    else if (strcmp(cmd, "A") == 0)
    {
        if (!usart3_link_enabled)
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
        else
        {
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
            work_stm_state = 1;

            USART3_SendFrame('A');   // кадр с CRC

            strcpy(reply,
                   "Terminal->'A'-> STM32: 'A': Led WORK_STM32 = ON\r\n");
        }
    }

    // Команда "a" — выключить синий LED STM32 и отправить кадр 'a'
    else if (strcmp(cmd, "a") == 0)
    {
        if (!usart3_link_enabled)
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
        else
        {
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);
            work_stm_state = 0;

            USART3_SendFrame('a');

            strcpy(reply,
                   "Terminal->'a'-> STM32: 'a': Led WORK_STM32 = OFF\r\n");
        }
    }

    // Команда "B" — включить WORK_ARD на Arduino (через кадр 'B')
    else if (strcmp(cmd, "B") == 0)
    {
        if (usart3_link_enabled)
        {
            USART3_SendFrame('B');
            work_ard_state = 1;

            strcpy(reply,
                   "Terminal->'B'-> ARD: 'B': Led WORK_ARD = ON\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "b" — выключить WORK_ARD на Arduino (через кадр 'b')
    else if (strcmp(cmd, "b") == 0)
    {
        if (usart3_link_enabled)
        {
            USART3_SendFrame('b');
            work_ard_state = 0;

            strcpy(reply,
                   "Terminal->'b'-> ARD: 'b': Led WORK_ARD = OFF\r\n");
        }
        else
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
    }

    // Команда "S" — запрос статуса (гибрид: кадр 'S' + локальная сводка)
    else if (strcmp(cmd, "S") == 0)
    {
        if (!usart3_link_enabled)
        {
            strcpy(reply, "USART3 link is OFF\r\n");
        }
        else
        {
            // Шлём кадр с командой 'S' на Arduino (он может ответить своим логом)
            USART3_SendFrame('S');

            // Пока на Arduino минимальная логика — используем своё локальное состояние
            const char *ard_state = work_ard_state ? "ON" : "OFF";

            GPIO_PinState st = HAL_GPIO_ReadPin(LD6_GPIO_Port, LD6_Pin);
            const char *stm_state = (st == GPIO_PIN_SET) ? "ON" : "OFF";

            sprintf(reply,
                    "Terminal->'S': ARD:Led WORK_ARD=%s, STM32:Led WORK_STM32=%s, "
                    "mode=%s, period=%lu ms\r\n",
                    ard_state,
                    stm_state,
                    blink_enabled ? "blink" : "static",
                    (unsigned long)blink_period_ms);
        }
    }

    // Пустая строка — просто игнорируем, без ответа
    else if (cmd[0] == '\0')
    {
        reply[0] = '\0';
    }

    // Любая неизвестная команда — ошибка
    else
    {
        strcpy(reply, "ERROR\r\n");
    }

    // Отправляем ответ, если он не пустой
    if (reply[0] != '\0')
    {
        usart_send_str(reply);
    }
}


// ================= ГЛАВНАЯ ЗАДАЧА USART =================
//
// Вызывать из main() в каждом проходе while(1).
// Делает:
//   1) Раз в 1 секунду отправляет "тик" по USART2 (если u2_on).
//   2) Обслуживает мигание LD3 (режим blink).
//   3) Обрабатывает нажатие кнопки и посылает 'B'/'b' кадр на Arduino.
//   4) Гасит LD5 после вспышки при приёме команды.
//   5) Гасит LD4 после вспышки при передаче кадра.
//
void USART_Task(void)
{
    // --- 1. Периодическая отправка tика по USART2 (если разрешено) ---
    if (usart2_stream_enabled && (HAL_GetTick() - usart_ts >= 1000))
    {
        usart_ts = HAL_GetTick();

        char buf[32];
        sprintf(buf, "%lu\r\n", HAL_GetTick());
        usart_send_str(buf);
    }

    // --- 2. Мигание LD3 в режиме blink ---
    USART_BlinkTask();

    // --- 3. Обработка нажатия кнопки (button_pressed_flag) ---
    if (button_pressed_flag)
    {
        button_pressed_flag = 0; // сбрасываем флаг

        uint32_t now = HAL_GetTick();
        // Простейший антидребезг: не чаще, чем раз в button_debounce_ms
        if ((uint32_t)(now - button_last_ts) < button_debounce_ms)
            return;
        button_last_ts = now;

        uint8_t ch;

        if (work_ard_state == 0)
        {
            // Считаем, что на Arduino LED сейчас ВЫКЛ → включаем (B)
            ch = 'B';
            work_ard_state = 1;
        }
        else
        {
            // Считаем, что на Arduino LED сейчас ВКЛ → выключаем (b)
            ch = 'b';
            work_ard_state = 0;
        }

        // Отправляем кадр с соответствующей командой
        USART3_SendFrame(ch);

        // Логируем только при включённом usart3_log_enabled
        if (usart3_log_enabled)
        {
            char logbuf[64];
            if (ch == 'B')
                sprintf(logbuf,
                        "STM32 Button->ARD: 'B': Led WORK_ARD = ON\r\n");
            else
                sprintf(logbuf,
                        "STM32 Button->ARD: 'b': Led WORK_ARD = OFF\r\n");
            usart_send_str(logbuf);
        }
    }

    // --- 4. Погасить LD5 после вспышки при приёме команды по USART2 ---
    if (ld5_rx_flash_active)
    {
        if ((int32_t)(HAL_GetTick() - ld5_rx_flash_deadline) >= 0)
        {
            HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_RESET);
            ld5_rx_flash_active = 0;
        }
    }

    // --- 5. Погасить LD4 после вспышки при передаче кадра по USART3 ---
    if (ld4_tx_flash_active)
    {
        if ((int32_t)(HAL_GetTick() - ld4_tx_flash_deadline) >= 0)
        {
            HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_RESET);
            ld4_tx_flash_active = 0;
        }
    }
}

// Запуск консольного приёма по USART2 в режиме ReceiveToIdle.
// Дальше при каждом блоке данных вызывается HAL_UARTEx_RxEventCallback().
void USART2_ConsoleStart(void)
{
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}

// Callback USART2 (ReceiveToIdle).
// Режем поток байтов на строки по '\r'/'\n' и передаём их в USART_CommandHandler().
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
            // Если rx_pos == 0 — это просто пустой Enter, игнорируем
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
                // Переполнение — сбрасываем текущую строку
                rx_pos = 0;
            }
        }
    }

    // Снова запускаем приём на весь буфер
    HAL_UARTEx_ReceiveToIdle_IT(&huart2, input_buffer, sizeof(input_buffer));
}


// Локальная функция обработки принятых от Arduino команд (CMD) с учётом CRC‑статуса.
static void handle_usart3_command(uint8_t cmd, int crc_ok)
{
    char logbuf[128];

    // Если CRC не сошёлся — логируем (при включённом usart3_log_enabled) и выходим.
    if (!crc_ok)
    {
        if (usart3_log_enabled)
        {
            sprintf(logbuf,
                    "ARD->STM32 CMD '%c' (0x%02X): CRC FAIL, ignored\r\n",
                    cmd, cmd);
            usart_send_str(logbuf);
        }
        return;
    }

    // CRC OK – выполняем команду (аналогично старому switch по usart3_rx_byte).
    switch (cmd)
    {
    case 'A':
        // Arduino сообщает: WORK_STM32 = ON
        HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
        work_stm_state = 1;

        if (usart3_log_enabled)
        {
            sprintf(logbuf,
                    "ARD Button->STM32: 'A': Led WORK_STM32 = ON (CRC OK)\r\n");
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
                    "ARD Button->STM32: 'a': Led WORK_STM32 = OFF (CRC OK)\r\n");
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
                    "ARD->STM32 CTRL: '%c' (0x%02X), CRC OK\r\n",
                    cmd, cmd);
            usart_send_str(logbuf);
        }
        break;

    default:
        // Неизвестная команда — молча игнорируем
        break;
    }
}


// Callback USART3: приём по 1 байту с USART3 (Arduino).
// Реализует конечный автомат для приёма кадров формата [0x55][CMD][CRC_L][CRC_H].
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    // ----- Приём по USART3 (линк с Arduino, кадры [0x55][CMD][CRC_L][CRC_H]) -----
    if (huart == &huart3)
    {
        uint8_t b = usart3_rx_byte;

        switch (u3_rx_state)
        {
        case U3_RX_WAIT_STX:
            // Ждём стартовый байт кадра
            if (b == 0x55)
            {
                u3_rx_state = U3_RX_WAIT_CMD;
            }
            break;

        case U3_RX_WAIT_CMD:
            // Приняли байт команды (CMD)
            u3_rx_cmd = b;
            u3_rx_state = U3_RX_WAIT_CRC_L;
            break;

        case U3_RX_WAIT_CRC_L:
            // Приняли младший байт CRC
            u3_rx_crc_l = b;
            u3_rx_state = U3_RX_WAIT_CRC_H;
            break;

        case U3_RX_WAIT_CRC_H:
        {
            // Приняли старший байт CRC — можно проверять
            uint8_t  crc_l    = u3_rx_crc_l;
            uint8_t  crc_h    = b;
            uint16_t crc_rx   = (uint16_t)crc_l | ((uint16_t)crc_h << 8);
            uint16_t crc_calc = CRC16_CCITT(&u3_rx_cmd, 1);   // CRC по байту CMD

            int crc_ok = (crc_rx == crc_calc);

            // Обработка команды (включая логи CRC OK / FAIL)
            handle_usart3_command(u3_rx_cmd, crc_ok);

            // Готовимся к следующему кадру
            u3_rx_state = U3_RX_WAIT_STX;
            break;
        }

        default:
            // На всякий случай сбрасываемся в ожидание STX
            u3_rx_state = U3_RX_WAIT_STX;
            break;
        }

        // Всегда перезапускаем приём следующего байта по USART3
        HAL_UART_Receive_IT(&huart3, &usart3_rx_byte, 1);
        return;
    }

    // ----- Остальные UART (например, USART2) здесь не обрабатываем -----
    // Для USART2 используется HAL_UARTEx_RxEventCallback (ReceiveToIdle),
    // поэтому внутри HAL_UART_RxCpltCallback() для него ничего делать не нужно.
}

