/*
 * my_modbus_master.c
 *
 *  Created on: Jun 7, 2026
 *      Author: mikhail
 *
 *  Этот модуль реализует очень простой Modbus RTU Master
 *  поверх уже настроенного UART (USART3).
 *
 *  Поддерживается только функция 0x03 (Read Holding Registers),
 *  один «висящий» запрос одновременно и разбор одного ответа.
 */

#include "my_modbus_master.h"
#include "my_modbus_crc.h"

#include "main.h"      // здесь объявлен тип UART_HandleTypeDef и huart3

// ------ НАСТРОЙКИ МАСТЕРА ------

// Макрос, указывающий, какой UART используется для Modbus Master.
// В проекте STM32F4 это huart3 (объявлен в main.c / main.h).
#define MB_MASTER_UART          huart3

// Таймаут ожидания ответа от slave, мс.
// Если по истечении этого времени полный кадр не собран — считается таймаут.
#define MB_MASTER_TIMEOUT_MS    1000u

// Максимальное количество регистров, которое мастер готов принять в ответе.
// Это ограничение размера внутреннего буфера и примера.
// Если нужно больше — увеличить это значение и MB_RSP_BUF_SIZE.
#define MB_MASTER_MAX_REGS      16u

// Размер входного буфера для ответа:
//   [адрес][функция][byteCount][данные...][CRC_L][CRC_H]
// Максимальное количество байт данных — MB_MASTER_MAX_REGS * 2.
#define MB_RSP_BUF_SIZE  (3 + MB_MASTER_MAX_REGS * 2 + 2)

// Простая машина состояний мастера:
//   MB_STATE_IDLE       – запросов нет, UART свободен;
//   MB_STATE_WAIT_RESP  – отправлен запрос, мастер ждёт ответа или таймаута.
typedef enum {
    MB_STATE_IDLE = 0,
    MB_STATE_WAIT_RESP
} MbState_t;

// huart3 определён в другом модуле (обычно в main.c), здесь объявляется как extern.
extern UART_HandleTypeDef huart3;

// Глобальный байт, в который HAL складывает принятый по USART3 байт.
// Определён в другом модуле (у пользователя – в my_file_USART.c).
extern uint8_t usart3_rx_byte;

// Текущее состояние мастера (IDLE/WAIT_RESP).
static MbState_t mb_state = MB_STATE_IDLE;

// Параметры текущего (последнего отправленного) запроса:
//   mb_req_slave – адрес slave;
//   mb_req_start – начальный адрес регистра;
//   mb_req_qty   – запрошенное количество регистров;
//   mb_req_tick  – отметка времени отправки (для таймаута).
static uint8_t  mb_req_slave = 0;
static uint16_t mb_req_start = 0;
static uint16_t mb_req_qty   = 0;
static uint32_t mb_req_tick  = 0;

// Входной буфер для ответа:
//   mb_rsp     – массив байт с принятым ответом;
//   mb_rsp_len – текущее количество принятых байт.
static uint8_t  mb_rsp[MB_RSP_BUF_SIZE];
static uint16_t mb_rsp_len = 0;

// ------------------- ВНУТРЕННИЕ ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ -------------------

// Сброс буфера приёма ответа (считает, что данные в mb_rsp теперь невалидны).
static void mb_reset_rx(void)
{
    mb_rsp_len = 0;
}

// Запуск приёма одного байта по UART с использованием прерываний.
// HAL будет класть принятый байт в глобальную переменную usart3_rx_byte
// и вызывать HAL_UART_RxCpltCallback.
static void mb_start_rx_it(void)
{
    HAL_UART_Receive_IT(&MB_MASTER_UART, &usart3_rx_byte, 1);
}

// Универсальная функция отправки произвольного массива байт по UART.
// Не содержит логики Modbus, просто обёртка над HAL_UART_Transmit.
static void mb_send(const uint8_t *data, uint16_t len)
{
    HAL_UART_Transmit(&MB_MASTER_UART, (uint8_t*)data, len, 100);
}

// Формирование и отправка запроса функции 0x03 (Read Holding Registers).
// На вход:
//   slave – адрес slave-устройства;
//   start – начальный адрес регистра;
//   qty   – количество регистров для чтения.
static void mb_send_read_holding(uint8_t slave, uint16_t start, uint16_t qty)
{
    // Локальный буфер без CRC: [slave][func][startHi][startLo][qtyHi][qtyLo]
    uint8_t frame[6];
    frame[0] = slave;
    frame[1] = 0x03;                 // код функции Read Holding Registers
    frame[2] = (start >> 8) & 0xFF;  // старший байт адреса
    frame[3] = (start     ) & 0xFF;  // младший байт адреса
    frame[4] = (qty   >> 8) & 0xFF;  // старший байт количества
    frame[5] = (qty       ) & 0xFF;  // младший байт количества

    // Подсчёт CRC16 Modbus по первым 6 байтам.
    uint16_t crc = Modbus_CRC16(frame, 6);
    uint8_t crcLo = crc & 0xFF;
    uint8_t crcHi = (crc >> 8) & 0xFF;

    // Итоговый кадр для отправки: первые 6 байт + CRC_L + CRC_H.
    uint8_t out[8];
    for (int i = 0; i < 6; i++) out[i] = frame[i];
    out[6] = crcLo;
    out[7] = crcHi;

    // Перед новой транзакцией очищается буфер приёма.
    mb_reset_rx();

    // Отправка кадра по UART.
    mb_send(out, 8);

    // Переключение мастера в состояние ожидания ответа,
    // запоминание параметров запроса и отметки времени.
    mb_state     = MB_STATE_WAIT_RESP;
    mb_req_tick  = HAL_GetTick();
    mb_req_slave = slave;
    mb_req_start = start;
    mb_req_qty   = qty;
}

// Разбор уже принятого ответа, лежащего в mb_rsp длиной mb_rsp_len.
// Предполагается, что при вызове кадр уже «закончен» по длине (FSM в OnByte).
static void mb_process_response(void)
{
    // Минимально допустимая длина ответа Modbus:
    // [addr][func][byteCount][минимум 1 байт данных][CRC_L][CRC_H] => 5 байт.
    if (mb_rsp_len < 5)
    {
        // Специальный код ошибки для «слишком короткого кадра».
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE1);
        return;
    }

    uint8_t addr = mb_rsp[0];  // адрес из ответа
    uint8_t func = mb_rsp[1];  // код функции/исключения

    // Проверка, что адрес в ответе совпадает с адресом запрошенного slave.
    if (addr != mb_req_slave)
    {
        // Кадр пришёл не от того, кому отправлялся запрос.
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE2);
        return;
    }

    // Проверка CRC: вычисляется по всем байтам, кроме последних двух (CRC_L/CRC_H).
    uint16_t crcCalc = Modbus_CRC16(mb_rsp, mb_rsp_len - 2);
    uint16_t crcRecv = (uint16_t)mb_rsp[mb_rsp_len - 2]
                     | ((uint16_t)mb_rsp[mb_rsp_len - 1] << 8);

    if (crcCalc != crcRecv)
    {
        // CRC не совпало – возможно, ошибка передачи.
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE3);
        return;
    }

    // Обработка исключения: для функции 0x03 это код 0x83 (0x80 + 0x03).
    if (func == 0x83)
    {
        // Минимальный кадр с исключением: [addr][func|0x80][excCode][CRC_L][CRC_H]
        if (mb_rsp_len < 5)
        {
            ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE4);
            return;
        }
        uint8_t excCode = mb_rsp[2];  // код исключения Modbus (01, 02, 03 ...)
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, excCode);
        return;
    }

    // Если это не обычный ответ на 0x03 – это не та функция, которую мастер ожидал.
    if (func != 0x03)
    {
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE5);
        return;
    }

    // Третий байт – количество байт данных (byteCount).
    uint8_t byteCount = mb_rsp[2];

    // Проверка, что общая длина кадра совпадает с указанным количеством байт данных:
    // [addr][func][byteCount][данные...][CRC_L][CRC_H]
    // => 3 + byteCount + 2 байт всего.
    if (mb_rsp_len != (uint16_t)(3 + byteCount + 2))
    {
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE6);
        return;
    }

    // Для holding-регистров каждый регистр 16-битный => 2 байта.
    // Поэтому byteCount должен быть чётным.
    if (byteCount % 2)
    {
        // Нечётное количество байт в данных – ошибка формата.
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE7);
        return;
    }

    // Количество регистров в ответе =
    // количество байт данных / 2.
    uint16_t regsCount = byteCount / 2;
    if (regsCount > MB_MASTER_MAX_REGS)
    {
        // Слишком много регистров для нашего статического буфера.
        ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE8);
        return;
    }

    // Локальный (static) буфер для раскодированных 16-битных регистров.
    static uint16_t regs[MB_MASTER_MAX_REGS];

    // Копирование полученных регистров из байтового буфера:
    // данные начинаются с индекса 3 (после addr, func, byteCount),
    // каждый регистр: [Hi][Lo].
    for (uint16_t i = 0; i < regsCount; i++)
    {
        uint8_t hi = mb_rsp[3 + 2*i];
        uint8_t lo = mb_rsp[3 + 2*i + 1];
        regs[i] = ((uint16_t)hi << 8) | lo;
    }

    // Уведомление внешнего кода (пользователя) о том, что успешный ответ получен,
    // и передача ему массива regs и информации о том,
    // с какого адреса и сколько регистров было прочитано.
    ModbusMaster_OnReadHoldingRegsOk(mb_req_slave, mb_req_start, regsCount, regs);
}

// -------------------------- ПУБЛИЧНЫЙ API МАСТЕРА --------------------------

// Инициализация стека Modbus Master.
// Вызывается один раз после инициализации UART (MX_USART3_UART_Init).
void ModbusMaster_Init(void)
{
    mb_state = MB_STATE_IDLE;  // переход в начальное состояние
    mb_reset_rx();             // очистка буфера приёма
    mb_start_rx_it();          // запуск приёма первого байта по USART3
}

// Периодическая задача мастера.
// Обычно вызывается в главном цикле while(1).
// Здесь реализован контроль таймаута ожидания ответа.
void ModbusMaster_Task(void)
{
    if (mb_state == MB_STATE_WAIT_RESP)
    {
        // Если с момента отправки запроса прошло больше MB_MASTER_TIMEOUT_MS,
        // а полный ответ так и не был собран – считаем таймаут.
        if ((HAL_GetTick() - mb_req_tick) > MB_MASTER_TIMEOUT_MS)
        {
            // Возвращаемся в IDLE, сбрасываем буфер
            // и сообщаем пользователю о таймауте специальным кодом 0xE0.
            mb_state = MB_STATE_IDLE;
            ModbusMaster_OnReadHoldingRegsError(mb_req_slave, 0xE0);
            mb_reset_rx();
        }
    }
}

// Запуск транзакции чтения holding-регистров (функция 0x03).
// Возвращаемые значения:
//   0   – запрос успешно сформирован и отправлен, мастер перешёл в ожидание;
//  -1   – мастер занят (предыдущий запрос ещё не завершён);
//  -2   – некорректное количество регистров (0 или больше MB_MASTER_MAX_REGS).
int ModbusMaster_ReadHoldingRegs(uint8_t slaveAddr,
                                 uint16_t startReg,
                                 uint16_t quantity)
{
    // Новый запрос можно отправить только когда мастер в состоянии IDLE.
    if (mb_state != MB_STATE_IDLE)
        return -1;

    // Защита от некорректных параметров количества регистров.
    if (quantity == 0 || quantity > MB_MASTER_MAX_REGS)
        return -2;

    // Формирование и отправка Modbus-запроса.
    mb_send_read_holding(slaveAddr, startReg, quantity);
    return 0;
}

// Обработчик одного принятого байта.
// Вызывается из HAL_UART_RxCpltCallback(huart3) каждый раз,
// когда HAL принял очередной байт по USART3.
void ModbusMaster_OnByte(uint8_t b)
{
    // Интерес представляют только байты, пришедшие во время ожидания ответа.
    if (mb_state != MB_STATE_WAIT_RESP)
        return;

    // Сохраняем байт в буфер ответа, если не достигнут предел размера.
    if (mb_rsp_len < MB_RSP_BUF_SIZE)
        mb_rsp[mb_rsp_len++] = b;

    // Как только в буфере собрано минимум 5 байт, можно смотреть заголовок
    // и понимать, когда кадр закончится.
    if (mb_rsp_len >= 5)
    {
        uint8_t func = mb_rsp[1];  // код функции/исключения

        if (func == 0x03)
        {
            // Для нормального ответа 0x03 третий байт – количество байт данных.
            uint8_t byteCount = mb_rsp[2];
            // Ожидаемая полная длина кадра:
            uint16_t expected = 3 + byteCount + 2;  // addr + func + byteCount + data + CRC

            // Если набрали как минимум expected байт – кадр готов к разбору.
            if (mb_rsp_len >= expected)
            {
                mb_state = MB_STATE_IDLE;
                mb_process_response();
                mb_reset_rx();
            }
        }
        else if (func == 0x83)
        {
            // Ответ-исключение для функции 0x03 имеет фиксированную длину 5 байт:
            // [addr][0x83][excCode][CRC_L][CRC_H]
            if (mb_rsp_len >= 5)
            {
                mb_state = MB_STATE_IDLE;
                mb_process_response();
                mb_reset_rx();
            }
        }
        // При желании здесь можно обработать и другие функции (0x06, 0x10 и т.д.).
    }
}

// ---------------------- WEAK-РЕАЛИЗАЦИИ КОЛЛБЭКОВ ----------------------

// Коллбэк вызывается при успешном ответе на ReadHoldingRegs:
//   slaveAddr  – адрес slave;
//   startReg   – начальный адрес регистра;
//   regsCount  – количество принятых регистров;
//   regs       – массив принятых значений (размер не меньше regsCount).
// В этом файле функция объявлена weak, чтобы пользователь мог
// переопределить её в своём модуле (например, в my_file_USART.c).
__attribute__((weak))
void ModbusMaster_OnReadHoldingRegsOk(uint8_t slaveAddr,
                                      uint16_t startReg,
                                      uint16_t regsCount,
                                      const uint16_t *regs)
{
    (void)slaveAddr;
    (void)startReg;
    (void)regsCount;
    (void)regs;
}

// Коллбэк вызывается при ошибке в процессе обработки ответа:
//  - таймаут ожидания (код 0xE0);
//  - некорректная длина/формат кадра (0xE1..0xE8);
//  - или собственный exception-код Modbus (0x01..0x0B и т.п.).
// Также объявлена weak, чтобы пользователь мог реализовать
// свою обработку (логирование, счётчики ошибок и т.д.).
__attribute__((weak))
void ModbusMaster_OnReadHoldingRegsError(uint8_t slaveAddr,
                                         uint8_t errorCode)
{
    (void)slaveAddr;
    (void)errorCode;
}
