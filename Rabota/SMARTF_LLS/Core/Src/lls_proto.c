/* lls_proto.c — CRC-8, длины кадров, сборка ответа и конечный автомат приёма.
 * Ни HAL, ни printf. Автомат собирает кадр строго по длине и CRC:
 *   31 aa 06 crc                                 → 4 байта
 *   3E aa cmd ... cargo crc                      → длина по cmd
 *   7E ... 7E                                    → PPP
 * Всё остальное — RAW (байт отбрасывается по одному). */
#include "lls_proto.h"
#include "app_config.h"
#include <string.h>

uint8_t lls_crc8(const uint8_t *data, uint32_t len)
{
    uint8_t crc = 0x00;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++)
            crc = (crc & 0x01) ? (uint8_t)((crc >> 1) ^ 0x8C)
                               : (uint8_t)(crc >> 1);
    }
    return crc;
}

uint16_t lls_rsp_len_by_cmd(uint8_t cmd)
{
    switch (cmd) {
    case 0x06: return 9;
    case 0xF0: return 18;
    case 0xFF: return 4;
    default:   return 0;
    }
}

/* ───────── старая проверка «по месту в буфере» (для тестов) ───────── */
uint16_t lls_rsp_check(const uint8_t *fr, uint16_t flen, uint16_t start)
{
    if (start + 4 > flen) return 0;
    if (fr[start] != LLS_RSP_HDR) return 0;
    uint16_t rl = lls_rsp_len_by_cmd(fr[start + 2]);
    if (!rl || start + rl > flen) return 0;
    if (lls_crc8(&fr[start], rl - 1) != fr[start + rl - 1]) return 0;
    return rl;
}

uint8_t lls_req_check(const uint8_t *fr, uint16_t flen, uint16_t i)
{
    if (i + LLS_REQ_LEN > flen) return 0;
    if (fr[i] != LLS_REQ_HDR || fr[i + 2] != LLS_FUNC) return 0;
    return lls_crc8(&fr[i], 3) == fr[i + 3];
}

/* ───────── конечный автомат приёма ───────── */
typedef enum {
    FR_IDLE = 0,
    FR_REQ,        /* 31 — ждём 3 байта */
    FR_RSP_CMD,    /* 3E — ждём код команды */
    FR_RSP_BODY,   /* 3E cmd — ждём тело + CRC */
    FR_PPP,        /* 7E — ждём закрывающий 7E */
    FR_PPP_ESC     /* 7E ... 7D — PPP escape (7E после 7D не считается концом) */
} fr_state_t;

static uint8_t  s_buf[LLS_FRAME_MAX];
static uint16_t s_len;         /* сколько в буфере */
static uint16_t s_need;        /* сколько должно быть всего */
static fr_state_t s_st;
static uint8_t  s_ppp_esc;

void lls_frame_reset(void)
{
    s_len = s_need = 0;
    s_st  = FR_IDLE;
    s_ppp_esc = 0;
}

uint16_t lls_frame_expected(void) { return s_need; }

void lls_frame_get(const uint8_t **buf, uint16_t *len)
{
    *buf = s_buf;
    *len = s_len;
}

/* вернуть 1 — кадр готов, 0 — нужен ещё байт, 2 — байт лишний (RAW) */
uint8_t lls_frame_feed(uint8_t b)
{
    /* приём нового байта в состоянии IDLE */
    if (s_st == FR_IDLE) {
        if (b == LLS_REQ_HDR) {
            s_buf[0] = b; s_len = 1; s_need = LLS_REQ_LEN; s_st = FR_REQ;
            return LLS_FEED_NONE;
        }
        if (b == LLS_RSP_HDR) {
            s_buf[0] = b; s_len = 1; s_need = 0; s_st = FR_RSP_CMD;
            return LLS_FEED_NONE;
        }
        if (b == LLS_PPP_FLAG) {
            s_buf[0] = b; s_len = 1; s_need = 0; s_st = FR_PPP;
            s_ppp_esc = 0;
            return LLS_FEED_NONE;
        }
        return LLS_FEED_RAW;                 /* не начало кадра */
    }

    if (s_len >= sizeof(s_buf)) {            /* защита от переполнения */
        lls_frame_reset();
        return LLS_FEED_RAW;
    }
    s_buf[s_len++] = b;

    switch (s_st) {
    /* ───── 31 aa 06 crc ───── */
    case FR_REQ:
        if (s_len < s_need) return LLS_FEED_NONE;
        if (lls_crc8(s_buf, 3) == s_buf[3]) {
            s_st = FR_IDLE;                  /* кадр готов */
            return LLS_FEED_FRAME;
        }
        /* CRC не сошёлся — это не запрос, байты уходят как RAW,
           но последний байт может быть началом нового кадра — отдадим его повторно */
        {
            uint8_t last = s_buf[s_len - 1];
            lls_frame_reset();
            if (last == LLS_REQ_HDR || last == LLS_RSP_HDR || last == LLS_PPP_FLAG)
                (void)lls_frame_feed(last);
        }
        return LLS_FEED_RAW;

    /* ───── 3E aa cmd ───── */
    case FR_RSP_CMD:
        if (s_len < 3) return LLS_FEED_NONE; /* ещё нет кода команды */
        s_need = lls_rsp_len_by_cmd(s_buf[2]);
        if (!s_need) {                       /* неизвестная команда — RAW */
            lls_frame_reset();
            return LLS_FEED_RAW;
        }
        s_st = FR_RSP_BODY;
        /* не выходим: возможно, байт — уже последний (для 0xFF len=4) */
        /* fallthrough */
    case FR_RSP_BODY:
        if (s_len < s_need) return LLS_FEED_NONE;
        if (lls_crc8(s_buf, s_need - 1) == s_buf[s_need - 1]) {
            s_st = FR_IDLE;
            return LLS_FEED_FRAME;
        }
        {
            uint8_t last = s_buf[s_len - 1];
            lls_frame_reset();
            if (last == LLS_REQ_HDR || last == LLS_RSP_HDR || last == LLS_PPP_FLAG)
                (void)lls_frame_feed(last);
        }
        return LLS_FEED_RAW;

    /* ───── 7E ... 7E (с учётом 7D escape) ───── */
    case FR_PPP:
    case FR_PPP_ESC:
        if (s_st == FR_PPP_ESC) {
            s_ppp_esc = 0;
            s_st = FR_PPP;
            return LLS_FEED_NONE;            /* байт после 7D — всегда данные */
        }
        if (b == LLS_PPP_ESC) {              /* 0x7D — экранирование */
            s_ppp_esc = 1;
            s_st = FR_PPP_ESC;
            return LLS_FEED_NONE;
        }
        if (b == LLS_PPP_FLAG && s_len > 1) {
            s_st = FR_IDLE;
            return LLS_FEED_FRAME;           /* PPP целиком */
        }
        return LLS_FEED_NONE;

    default:
        lls_frame_reset();
        return LLS_FEED_RAW;
    }
}

/* ───────── сборка ответа ───────── */
uint8_t lls_rsp_build(uint8_t *buf, const lls_rsp_req_t *r)
{
    buf[0] = LLS_RSP_HDR;
    buf[1] = r->addr;
    buf[2] = LLS_FUNC;
    buf[3] = (uint8_t)r->T;
    buf[4] = (uint8_t)(r->N & 0xFF);
    buf[5] = (uint8_t)(r->N >> 8);
    buf[6] = r->F;
    buf[7] = 0x00;
    buf[8] = lls_crc8(buf, 8);
    return 1;
}

uint8_t lls_is_ppp(const uint8_t *fr, uint16_t flen)
{
    return (uint8_t)(flen >= 2 && fr[0] == LLS_PPP_FLAG && fr[flen - 1] == LLS_PPP_FLAG);
}
