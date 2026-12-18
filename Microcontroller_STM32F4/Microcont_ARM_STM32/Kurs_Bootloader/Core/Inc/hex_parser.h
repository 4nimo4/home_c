/**
  ******************************************************************************
  * @file    hex_parser.h
  * @brief   Разбор строк Intel HEX: проверка структуры и контрольной суммы,
  *          извлечение адреса/данных, обработка расширенных адресов (тип 04/05).
  ******************************************************************************
  */
#ifndef HEX_PARSER_H
#define HEX_PARSER_H

#include <stdint.h>
#include <stddef.h>

/* Коды возврата ParseHexLine() -------------------------------------------- */
typedef enum {
    HEX_OK             = 0,   /* строка корректна, данные разобраны           */
    HEX_ERR_FORMAT     = 1,   /* не начинается с ':', нет CR/LF, странные символы */
    HEX_ERR_LENGTH     = 2,   /* LL не совпадает с фактической длиной        */
    HEX_ERR_CHECKSUM   = 3,   /* контрольная сумма не сходится                */
    HEX_ERR_HEXCHAR    = 4,   /* недопустимый hex-символ (не 0-9 A-F)         */
    HEX_ERR_TYPE       = 5,   /* неизвестный тип записи                      */
    HEX_ERR_UNSUPPORTED= 6,   /* тип 02/03/05 в этой версии не поддерживаются */
    HEX_EOF            = 7,   /* запись тип 01 (EOF) — обновление завершено  */
    HEX_BUFFER_FULL    = 8    /* буфер образа заполнен целиком               */
} HexStatus_t;

/* Одна разобранная запись ------------------------------------------------- */
#define HEX_MAX_DATA_LEN  255u   /* по спецификации LL — один байт (0..255) */

typedef struct {
    uint8_t  length;                  /* LL из записи                       */
    uint32_t address;                 /* абсолютный адрес                   */
    uint8_t  type;                    /* TT: 00/01/04/05                    */
    uint8_t  data[HEX_MAX_DATA_LEN];  /* КОПИЯ данных, живёт после return   */
    uint8_t  data_len;                /* = length                           */
} HexRecord_t;

/**
  * @brief  Разобрать одну строку Intel HEX.
  * @param  line   Строка, начинающаяся с ':' и заканчивающаяся '\n' или '\0'.
  * @param  line_len Длина строки без завершающего '\0' (не считая '\n').
  * @param  rec    Куда положить результат.
  * @retval HEX_OK/HEX_EOF/HEX_ERR_* — см. HexStatus_t.
  *
  * Правила:
  *  - строка должна начинаться с ':', иметь чётное число hex-символов;
  *  - LL = (line_len - 1)/2 - 5  (1 символ ':' + LL байт + 5 байт CRC/адр/тип);
  *  - проверяется checksum: сумма всех байт (LL AA TT DD... CC) & 0xFF == 0.
  */
HexStatus_t Hex_ParseLine(const char *line, size_t line_len, HexRecord_t *rec);

/**
  * @brief  Применить разобранную запись к внутреннему состоянию парсера
  *         (обновляет upper_address для типов 04/05).
  * @param  rec     Результат Hex_ParseLine().
  * @param  p_upper Указатель на текущее верхнее слово адреса (16 бит), живёт
  *                 между вызовами.
  * @retval 0       запись учтена (тип 00/04/05), данные в rec уже привязаны к
  *                 абсолютному адресу (rec->address на выходе).
  */
int Hex_ApplyRecord(HexRecord_t *rec, uint16_t *p_upper);

/**
  * @brief  Записать одну разобранную запись в RAM-буфер образа.
  * @retval 0 в буфере есть место, -1 — адрес вне диапазона.
  */
int Hex_WriteToBuffer(const HexRecord_t *rec,
                      uint8_t *buffer, uint32_t buffer_base, uint32_t buffer_size);

/* Утилиты --------------------------------------------------------------- */
int  Hex_CharToNibble(char c);                 /* -1 если не hex */
uint32_t Hex_CRC32(const uint8_t *data, uint32_t len, uint32_t seed);

#endif /* HEX_PARSER_H */
