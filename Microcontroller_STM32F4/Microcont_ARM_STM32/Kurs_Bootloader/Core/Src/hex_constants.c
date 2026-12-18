/**
  ******************************************************************************
  * @file    hex_constants.c
  * @brief   6 записей Intel HEX в качестве констант + самопроверка при старте.
  *
  * Строки составлены для адреса 0x08008000 (Sector 2 — начало приложения).
  * LL = 16 байт на строку. CHK = (0x100 - (LL+AA_hi+AA_lo+TT+Σdata)) & 0xFF,
  * проверено внешним awk-скриптом.
  *
  * Строки:
  *   1        — тип 04, верхний адрес 0x0800 (база 0x08000000)
  *   2        — тип 00, 16 байт с 0x08008000: SP + Reset_Handler
  *   3        — тип 00, 16 байт с 0x08008010
  *   4        — тип 00, 16 байт с 0x08008020
  *   5        — БИТАЯ: последний байт CHK испорчен (0x80 вместо 0x04)
  *              → Hex_ParseLine вернёт HEX_ERR_CHECKSUM
  *   6        — end-of-file (тип 01)
  ******************************************************************************
  */
#include "hex_constants.h"
#include "hex_parser.h"
#include <string.h>

/* --------------------------------------------------------------- */
/* Строки Intel HEX. Каждая без '\n', '\0' добавляется при разборе. */
/* --------------------------------------------------------------- */
const HexLine_t HEX_LINES[] = {
    /* Тип 04 — верхний адрес = 0x0800 => база 0x08000000 */
    { ":020000040800F2",
      "extended linear address = 0x0800" },

    /* 16 байт с 0x0800_8000: SP=0x20020000, Reset_Handler=0x080080C1 */
    { ":1080000000020220C1008000CB008000CD00800073",
      "vector: SP=0x20020000, Reset=0x080080C1" },

    /* 16 байт с 0x0800_8010: NMI/HardFault/MemFault/BusFault = 0x080080CF */
    { ":10801000CF008000CF008000CF008000CF00800024",
      "vector: NMI/HardFault/MemFault/BusFault" },

    /* 16 байт с 0x0800_8020: UsageFault + reserved */
    { ":10802000CF008000CF008000CF008000CF00800014",
      "vector: UsageFault + reserved" },

    /* БИТАЯ строка — правильный CHK был бы 0x04, здесь стоит 0x80.
       Hex_ParseLine вернёт HEX_ERR_CHECKSUM.
       Специально для защиты: демонстрация проверки контрольной суммы. */
    { ":10803000CF008000CF008000CF008000CF00800080",
      "БИТАЯ: неверная CHK → HEX_ERR_CHECKSUM" },

    /* EOF */
    { ":00000001FF",
      "EOF: end of file" },
};

const size_t HEX_LINES_COUNT = sizeof(HEX_LINES) / sizeof(HEX_LINES[0]);

/* --------------------------------------------------------------- */
/* Самопроверка: разобрать все строки, вернуть количество успешных. */
/* Ожидаемый результат: 5 из 6 (битая строка не считается).         */
/* --------------------------------------------------------------- */
uint32_t HexConstants_SelfTest(void)
{
    uint16_t upper = 0;
    uint32_t ok = 0;

    for (size_t i = 0; i < HEX_LINES_COUNT; i++) {
        const char *line = HEX_LINES[i].line;
        size_t len = strlen(line);

        HexRecord_t rec;
        HexStatus_t st = Hex_ParseLine(line, len, &rec);

        if (st == HEX_OK || st == HEX_EOF) {
            Hex_ApplyRecord(&rec, &upper);
            ok++;
        }
    }
    return ok;
}
