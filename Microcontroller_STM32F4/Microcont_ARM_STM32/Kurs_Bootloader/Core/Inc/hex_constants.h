/**
  ******************************************************************************
  * @file    hex_constants.h
  * @brief   5–6 строк Intel HEX в качестве констант для демонстрации
  *          обработки в задании курсовой.
  *
  *  Строки 1–4: корректные, покрывают запись данных в приложение (0x08008000).
  *  Строка 5  : намеренно испорчена — неверная контрольная сумма (ERR_CHECKSUM).
  *  Строка 6  : End-of-file запись типа 01.
  ******************************************************************************
  */
#ifndef HEX_CONSTANTS_H
#define HEX_CONSTANTS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *line;    /* текст строки БЕЗ '\0' или '\n' */
    const char *note;    /* комментарий для отчёта/логов    */
} HexLine_t;

extern const HexLine_t HEX_LINES[];
extern const size_t    HEX_LINES_COUNT;

/**
  * @brief Проверить и разобрать все константные строки через Hex_ParseLine,
  *        вывести результат по UART2 (printf-style, через ITM/USART).
  * @retval количество успешно разобранных строк.
  */
uint32_t HexConstants_SelfTest(void);

#endif /* HEX_CONSTANTS_H */
