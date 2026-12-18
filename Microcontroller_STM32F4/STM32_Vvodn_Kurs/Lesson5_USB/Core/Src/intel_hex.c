/*
 * intel_hex.c
 *
 *  Created on: Jun 11, 2026
 *      Author: mikhail
 *
 *  Формирование ответа в формате Intel HEX и отправка его по USB CDC.
 *
 *  Реализована одна функция:
 *    void IntelHex_SendMemory(uint32_t start_addr, uint32_t size_bytes);
 *
 *  Она:
 *    - читает указанное число байт из памяти МК, начиная с start_addr;
 *    - формирует строки Intel HEX:
 *         1) расширенный линейный адрес (тип 04),
 *         2) одну или несколько строк данных (тип 00) по 16 байт,
 *         3) строку EOF (тип 01);
 *    - складывает всё это в один текстовый буфер;
 *    - отправляет его одним вызовом CDC_Transmit_FS().
 */

#include "intel_hex.h"
#include "usbd_cdc_if.h"
#include <stdio.h>
#include <string.h>

// Один общий буфер: сюда складываются ВСЕ строки Intel HEX + CRLF.
// 512 байт с запасом достаточно для нескольких строк данных.
static char hex_out_buf[512];

/*
 * Вычисление контрольной суммы для одной записи Intel HEX.
 *
 * record[] — массив байт:
 *   [0]  = ByteCount
 *   [1]  = AddrHi
 *   [2]  = AddrLo
 *   [3]  = RecordType
 *   [4+] = Data (если есть)
 *
 * Правило: сумма всех байт записи (включая байт контрольной суммы) должна быть 0 (mod 256).
 * Поэтому мы суммируем все байты, а затем берём отрицание: checksum = -sum.
 */
static uint8_t intel_hex_checksum(const uint8_t *record, uint8_t len)
{
    uint8_t sum = 0;
    for (uint8_t i = 0; i < len; i++)
        sum += record[i];
    return (uint8_t)(-sum);
}

/*
 * Формирование и отправка блока Intel HEX.
 *
 * start_addr  – начальный адрес в памяти МК (обычно 0x08000000).
 * size_bytes  – количество байт, которые нужно отдать (по заданию — второй параметр команды).
 *
 * Для небольших объёмов (десятки байт) проще всего:
 *   1) сформировать весь текст в одном буфере,
 *   2) отправить его одним CDC_Transmit_FS().
 */
void IntelHex_SendMemory(uint32_t start_addr, uint32_t size_bytes)
{
    if (size_bytes == 0)
        return;

    const uint8_t rec_len = 16;      // максимально 16 данных байт на строку
    uint32_t addr = start_addr;      // текущий адрес чтения
    uint32_t end  = start_addr + size_bytes;

    char *p = hex_out_buf;           // текущая позиция записи в текстовый буфер
    size_t left = sizeof(hex_out_buf); // оставшееся свободное место в буфере

    // ---------- 1) Extended linear address record (type 04) ----------
    //
    // Формат:
    //   :02000004HHHHCC
    //
    // HHHH = старшие 16 бит базового адреса (start_addr >> 16).
    uint16_t high = (uint16_t)(start_addr >> 16);
    {
        uint8_t rec[6];
        uint8_t idx = 0;

        uint8_t  byte_count = 2;      // длина поля данных = 2 байта (HHHH)
        uint16_t addr_field = 0x0000; // адрес внутри сегмента = 0
        uint8_t  type       = 0x04;   // тип записи = расширенный линейный адрес

        rec[idx++] = byte_count;
        rec[idx++] = (uint8_t)(addr_field >> 8);
        rec[idx++] = (uint8_t)(addr_field & 0xFF);
        rec[idx++] = type;
        rec[idx++] = (uint8_t)(high >> 8);
        rec[idx++] = (uint8_t)(high & 0xFF);

        uint8_t csum = intel_hex_checksum(rec, idx);

        // Пишем строку вида ":02000004HHHHCC\r\n" в общий буфер
        int n = snprintf(p, left,
                         ":%02X%04X%02X%02X%02X%02X\r\n",
                         byte_count,
                         addr_field,
                         type,
                         (uint8_t)(high >> 8),
                         (uint8_t)(high & 0xFF),
                         csum);
        if (n < 0 || (size_t)n >= left) return;
        p    += n;
        left -= (size_t)n;
    }

    // ---------- 2) Data records (type 00) ----------
    //
    // Формат каждой строки:
    //   :LLAAAA00DDDD...DDCC
    //   LL   – количество байт данных (до 16),
    //   AAAA – младшие 16 бит адреса,
    //   00   – тип записи (data),
    //   D... – сами данные,
    //   CC   – контрольная сумма.
    while (addr < end && left > 80)   // 80 – грубый запас на длину одной строки
    {
        uint8_t line_len = rec_len;
        if (addr + line_len > end)
            line_len = (uint8_t)(end - addr); // последняя строка может быть короче 16 байт

        uint16_t ofs = (uint16_t)(addr & 0xFFFF); // смещение внутри текущего 64К блока

        uint8_t rec[1 + 2 + 1 + 16]; // ByteCount + AddrHi + AddrLo + Type + Data[<=16]
        uint8_t idx = 0;

        rec[idx++] = line_len;
        rec[idx++] = (uint8_t)(ofs >> 8);
        rec[idx++] = (uint8_t)(ofs & 0xFF);
        rec[idx++] = 0x00; // type 00 (data)

        // Читаем байты из памяти МК по текущему адресу
        uint8_t *mp = (uint8_t*)addr;
        for (uint8_t i = 0; i < line_len; i++)
            rec[idx++] = mp[i];

        uint8_t csum = intel_hex_checksum(rec, idx);

        // Пишем начало строки ":LLAAAA00" в текстовый буфер
        int n = snprintf(p, left, ":%02X%04X%02X", rec[0], ofs, 0x00);
        if (n < 0 || (size_t)n >= left) return;
        p    += n;
        left -= (size_t)n;

        // Добавляем байты данных DD...DD
        for (uint8_t i = 0; i < line_len && left > 4; i++)
        {
            n = snprintf(p, left, "%02X", rec[4 + i]);
            if (n < 0 || (size_t)n >= left) return;
            p    += n;
            left -= (size_t)n;
        }

        // Добавляем контрольную сумму и CRLF
        n = snprintf(p, left, "%02X\r\n", csum);
        if (n < 0 || (size_t)n >= left) return;
        p    += n;
        left -= (size_t)n;

        // Переходим к следующему блоку данных
        addr += line_len;
    }

    // ---------- 3) EOF record ----------
    //
    // Формат:
    //   :00000001FF
    //
    // Обозначает конец файла/потока Intel HEX.
    if (left > 16)
    {
        int n = snprintf(p, left, ":00000001FF\r\n");
        if (n < 0) return;
        p    += n;
        left -= (size_t)n;
    }

    // ---------- 4) Отправляем весь буфер одним CDC_Transmit_FS ----------
    //
    // На выходе в hex_out_buf лежит последовательность строк:
    //   :02000004HHHHCC\r\n
    //   :LLAAAA00DD...CC\r\n
    //   :00000001FF\r\n
    //
    // Отправляем всё сразу — это проще и надёжнее, чем слать каждую строку по отдельности.
    uint16_t total_len = (uint16_t)(p - hex_out_buf);
    if (total_len > 0)
    {
        // Простой вариант: если стек USB занят (BUSY) — немного подождём в цикле.
        // Объём данных маленький, поэтому риск заметного "зависания" крайне мал.
        while (CDC_Transmit_FS((uint8_t*)hex_out_buf, total_len) == USBD_BUSY)
        {
            // Здесь можно было бы выйти и попробовать позже (через флаг),
            // но для учебной задачи достаточно простого ожидания.
        }
    }
}
