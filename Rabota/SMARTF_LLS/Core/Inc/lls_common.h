/* lls_common.h — общие типы и константы протокола LLS */
#ifndef LLS_COMMON_H
#define LLS_COMMON_H

#include "main.h"
#include <stdint.h>

typedef enum {
    LLS_ST_EMPTY = 0,   /* никто не отвечает — можно занять */
    LLS_ST_BUSY  = 1,   /* адрес занят на шине */
    LLS_ST_OURS  = 2,   /* отвечаем мы */
} lls_state_t;

/* кто владеет значениями адреса */
typedef enum {
    LLS_SRC_NONE   = 0, /* свободен, никто не пишет */
    LLS_SRC_MANUAL = 1, /* пишет человек: set / on (diag) */
    LLS_SRC_ESP    = 2, /* пишет мост ESP32 (work) */
} lls_src_t;

typedef struct {
    uint16_t    N;
    int8_t      T;
    uint8_t     F;
    lls_state_t state;
    lls_src_t   src;
} lls_value_t;

/* один кадр-ответ: кто и с какими данными */
typedef struct {
    uint8_t  addr;
    uint16_t N;
    int8_t   T;
    uint8_t  F;
} lls_rsp_req_t;

/* метка времени в микросекундах (DWT) */
uint32_t us_now(void);

#endif /* LLS_COMMON_H */
