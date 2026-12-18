/**
  ******************************************************************************
  * @file    hex_parser.c
  * @brief   Разбор строк Intel HEX.
  ******************************************************************************
  */
#include "hex_parser.h"
#include <string.h>



int Hex_CharToNibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* CRC-32 (IEEE 802.3 / zlib / PNG), reflected 0xEDB88320, init/final 0xFFFFFFFF.
   Инкрементально: seed при первом вызове = 0xFFFFFFFF,
   после последнего блока — XOR 0xFFFFFFFF (см. main.c). */
uint32_t Hex_CRC32(const uint8_t *data, uint32_t len, uint32_t seed)
{
    uint32_t crc = seed;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1UL)));
        }
    }
    return crc;
}

/* ---- Разбор одной строки ------------------------------------------------ */
HexStatus_t Hex_ParseLine(const char *line, size_t line_len, HexRecord_t *rec)
{
    if (!line || !rec) { return HEX_ERR_FORMAT; }

    /* Минимальная структура: ':' + LL + AA(2) + TT(1) + CC(1) = 2 + 6 = 8 символов + '\0' */
    if (line_len < 8)  { return HEX_ERR_FORMAT; }
    if (line[0] != ':'){ return HEX_ERR_FORMAT; }

    /* Привести к виду без завершающего '\n' — считать количество hex-пар */
    if (line_len >= 2 && line[line_len - 1] == '\n') { line_len--; }
    if (line_len >= 1 && line[line_len - 1] == '\r') { line_len--; }

    if (((line_len - 1) % 2) != 0) { return HEX_ERR_FORMAT; }

    /* Разбор в байты: 1 символ ':' + N байт */
    uint8_t bytes[260];   /* максимум 255 + 5 = 260; реально в курсовой < 32 */
    size_t  nbytes = (line_len - 1) / 2;
    if (nbytes > sizeof(bytes)) { return HEX_ERR_LENGTH; }

    for (size_t i = 0; i < nbytes; i++) {
        int hi = Hex_CharToNibble(line[1 + i*2]);
        int lo = Hex_CharToNibble(line[2 + i*2]);
        if (hi < 0 || lo < 0) { return HEX_ERR_HEXCHAR; }
        bytes[i] = (uint8_t)((hi << 4) | lo);
    }

    /* Проверка длины: LL должен совпадать с (nbytes - 5) */
    uint8_t LL = bytes[0];
    if ((uint32_t)(LL + 5) != nbytes) { return HEX_ERR_LENGTH; }

    /* Control checksum: сумма всех байт должна дать 0x00 в младшем байте */
    uint8_t sum = 0;
    for (size_t i = 0; i < nbytes; i++) { sum += bytes[i]; }
    if (sum != 0) { return HEX_ERR_CHECKSUM; }

    /* Поля */
    uint16_t AA = (uint16_t)((bytes[1] << 8) | bytes[2]);
    uint8_t  TT = bytes[3];

    rec->length  = LL;
    rec->address = AA;          /* для типов 04/05 это upper-слово */
    rec->type    = TT;
    rec->data_len = rec->length;
    memcpy(rec->data, &bytes[4], rec->length);   /* копируем данные после LL/AA/TT  */

    switch (TT) {
        case 0x00: return HEX_OK;   /* data */
        case 0x01: return HEX_EOF;  /* end of file */
        case 0x04: return HEX_OK;   /* extended linear address */
        case 0x05: return HEX_OK;   /* extended start address */
        case 0x02: return HEX_ERR_UNSUPPORTED; /* ext. segment */
        case 0x03: return HEX_ERR_UNSUPPORTED; /* start segment */
        default:   return HEX_ERR_TYPE;
    }
}

/* ---- Обновить состояние upper-адреса, привязать абсолютный адрес -------- */
int Hex_ApplyRecord(HexRecord_t *rec, uint16_t *p_upper)
{
    if (!rec || !p_upper) { return -1; }

    switch (rec->type) {
        case 0x00:
            /* Данные: абсолютный = (upper << 16) | AA */
            rec->address = ((uint32_t)(*p_upper) << 16) | rec->address;
            return 0;

        case 0x04:
            /* Расширенный линейный адрес: AA — старшие 16 бит */
            if (rec->data_len != 2) { return -1; }
            *p_upper = (uint16_t)((rec->data[0] << 8) | rec->data[1]);
            return 0;

        case 0x05:
            /* Расширенный адрес старта — для нас не принципиален */
            return 0;

        case 0x01:   /* EOF — применять нечего, но и не ошибка */
            return 0;

        default:
            return -1;
    }
}

/* ---- Запись данных в RAM-буфер образа ----------------------------------- */
int Hex_WriteToBuffer(const HexRecord_t *rec,
                      uint8_t *buffer, uint32_t buffer_base, uint32_t buffer_size)
{
    if (!rec || rec->type != 0x00 || !buffer) { return 0; }

    if (rec->address < buffer_base) { return -1; }
    uint32_t off = rec->address - buffer_base;
    if (off + rec->data_len > buffer_size) { return -1; }

    memcpy(&buffer[off], rec->data, rec->data_len);
    return 0;
}

