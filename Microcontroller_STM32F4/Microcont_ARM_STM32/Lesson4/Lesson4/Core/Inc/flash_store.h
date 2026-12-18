/*
 * flash_store.h
 * ============================================================================
 *  Модуль хранения данных во внутренней Flash микроконтроллера STM32F407VGT6.
 *
 *  Sector 11 = 0x080E0000 .. 0x080FFFFF (128 КБ)  — 4096 слотов по 32 байта.
 *  Линкеру доступны только 0x08000000..0x080DFFFF (896 КБ), см. .ld.
 * ============================================================================
 */

#ifndef INC_FLASH_STORE_H_
#define INC_FLASH_STORE_H_

#include "main.h"   /* HAL + uint32_t/uint16_t + GPIOD/GPIO_PIN_x */
#include <assert.h>

/* ============================================================================
 *  ГЕОМЕТРИЯ СЕКТОРА ДАННЫХ
 * ==========================================================================*/
#define FLASH_USER_SECTOR_NUM     FLASH_SECTOR_11
#define FLASH_USER_SECTOR_ADDR    0x080E0000UL
#define FLASH_USER_SECTOR_SIZE    (128UL * 1024UL)        /* 131072 байт */
#define RECORD_SIZE               32U
#define RECORD_WORDS              (RECORD_SIZE / 4U)      /* 8 слов */
#define REASON_TEXT_LEN           8U                      /* 7 символов + '\0' */
#define RECORD_MAX_COUNT          (FLASH_USER_SECTOR_SIZE / RECORD_SIZE)  /* 4096 */

/* ============================================================================
 *  ЖУРНАЛ СБРОСОВ (Задача 1) — Sector 11, те же 32-байтные слоты
 * ==========================================================================*/
#define RESET_MAGIC               0xC5C55A5AUL

/* ============================================================================
 *  СТАТУСЫ ОПЕРАЦИЙ ЗАПИСИ
 * ==========================================================================*/
typedef enum
{
    FS_OK             = 0,   /* запись выполнена успешно                    */
    FS_SKIP_SAME_DATA = 1,   /* данные совпали с предыдущими — НЕ писали    */
    FS_ERR_ERASE      = 2,   /* не удалось стереть сектор                   */
    FS_ERR_PROGRAM    = 3,   /* не удалось запрограммировать слово          */
    FS_ERR_NO_SPACE   = 4    /* нет свободного слота (на будущее)           */
} FsResult_t;

/* ============================================================================
 *  ПУБЛИЧНЫЙ API МОДУЛЯ
 * ==========================================================================*/

/* Принудительно стереть весь сектор данных (Sector 11).
 * Возвращает FS_OK или FS_ERR_ERASE. */
FsResult_t flash_store_erase_all(void);

/* Время сброса — 8 байт, значения в BCD (как отдаёт RTC_FORMAT_BCD). */
typedef struct
{
    uint8_t hour, minute, second;   /* BCD */
    uint8_t day, month, weekday;    /* BCD, weekday: пн=1..вс=7 */
    uint8_t year;                   /* BCD 00..99 */
    uint8_t pad;                    /* выравнивание */
} RtcStamp_t;

/* Запись о сбросе — РОВНО 32 байта.
 *  offset  поле             размер
 *  0x00    magic            4
 *  0x04    counter          4
 *  0x08    csr_snapshot     4
 *  0x0C    reason[8]        8
 *  0x14    stamp            8   (RtcStamp_t, 8× uint8_t)
 *  0x1C    uptime_ms        4
 *                          --
 *                          32
 */
typedef struct
{
    uint32_t   magic;                    /* 0x00 (4) */
    uint32_t   counter;                  /* 0x04 (4) */
    uint32_t   csr_snapshot;             /* 0x08 (4) */
    char       reason[REASON_TEXT_LEN];  /* 0x0C (8) */
    RtcStamp_t stamp;                    /* 0x14 (8) */
    uint32_t   uptime_ms;                /* 0x1C (4) */
} ResetRecord_t;                         /* = 32 байта */

static_assert(sizeof(ResetRecord_t) == 32, "ResetRecord_t must be 32 bytes");

typedef union
{
    ResetRecord_t rec;
    uint32_t      words[RECORD_WORDS];
    uint8_t       bytes[RECORD_SIZE];
} ResetUnion_t;

FsResult_t flash_reset_store_write(const ResetUnion_t *data);
uint16_t   flash_reset_store_read_last(ResetUnion_t *out);

#endif /* INC_FLASH_STORE_H_ */
