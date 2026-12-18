/* svc_bus_sniffer.c — приём байта в ISR, печать и ответы — в poll().
 * Кадр собирается автоматом lls_frame_feed() по длине и CRC,
 * GAP больше не рулит разбором — только сбрасывает «зависший» кадр. */
#include "svc_bus_sniffer.h"
#include "usart.h"
#include "drv_lls485.h"
#include "lls_proto.h"
#include "lls_table.h"
#include "lls_bus.h"
#include "app_config.h"
#include "ui_console.h"
#include "log.h"
#include <stdio.h>
#include <string.h>

/* ───── очередь собранных кадров (ISR пишет, poll читает) ───── */
static uint8_t           s_q[LLS_Q_FRAMES][LLS_FRAME_MAX];
static uint16_t          s_q_len[LLS_Q_FRAMES];
static volatile uint8_t  s_q_head, s_q_tail;

/* ───── сырой мусор между кадрами ───── */
static uint8_t  s_raw[LLS_FRAME_MAX];
static uint16_t s_raw_len;
static uint32_t s_raw_t;

static uint8_t  s_log_on = 1;
static uint8_t  s_last_addr;
static uint32_t s_t_prev;

/* счётчики: c_ore инкрементится в ISR, остальные — в poll */
static volatile uint32_t c_req, c_rsp, c_ppp, c_raw, c_ore;

/* ───── печать накопленного буфера ───── */
static void frame_flush(char *buf, uint16_t *pos)
{
    if (*pos == 0) return;
    for (uint16_t i = 0; i < *pos; i++) log_putb((uint8_t)buf[i]);
    *pos = 0;
    buf[0] = 0;
    log_flush();
}

/* ───────── разбор собранного кадра (только из poll) ───────── */
static void frame_print(const uint8_t *fr, uint16_t flen)
{
    if (flen == 0) return;

    char     buf[LLS_LOG_LINE_MAX];
    uint16_t pos = 0;

#define APP(...) do { \
    int _n = snprintf(buf + pos, sizeof(buf) - pos, __VA_ARGS__); \
    if (_n > 0) pos += (uint16_t)_n; \
    if (pos >= sizeof(buf)) pos = (uint16_t)(sizeof(buf) - 1); \
} while (0)
#define FLUSH() frame_flush(buf, &pos)

    /* ───── PPP ───── */
    if (lls_is_ppp(fr, flen)) {
        if (s_log_on) {
            APP("RX ");
            for (uint16_t i = 0; i < flen; i++) APP("%02X ", fr[i]);
            APP(" (PPP)\r\n");
            FLUSH();
        }
        c_ppp++;
        return;
    }

    /* ───── ответ 3E aa 06 cargo crc ───── */
    if (flen == LLS_RSP_LEN && fr[0] == LLS_RSP_HDR) {
        uint8_t a = fr[1];
        if (lls_crc8(fr, flen - 1) == fr[flen - 1]) {
            const char *mark = (a >= LLS_ADDR_FIRST && a <= LLS_ADDR_LAST) ? "" : " (не наш)";
            if (s_log_on) {
                APP("RX ");
                for (uint16_t k = 0; k < flen; k++) APP("%02X ", fr[k]);
                APP("%s\r\n", mark);
                FLUSH();
            }
            c_rsp++;
            lls_table_mark_busy(a);
            return;
        }
    }

    /* ───── запрос 31 aa 06 crc ───── */
    if (flen == LLS_REQ_LEN && fr[0] == LLS_REQ_HDR && fr[2] == LLS_FUNC) {
        if (lls_crc8(fr, 3) == fr[3]) {
            uint8_t a = fr[1];
            const char *mark = (a >= LLS_ADDR_FIRST && a <= LLS_ADDR_LAST) ? "" : " (не наш)";
            s_last_addr = a;
            if (s_log_on) {
                APP("RX 31 %02X 06 %02X%s\r\n", a, fr[3], mark);
                FLUSH();
            }
            c_req++;
            lls_value_t *v = lls_table_get(a);
            if (v && v->state == LLS_ST_OURS) {
                lls_rsp_req_t r = { a, v->N, v->T, v->F };
                (void)lls_bus_pend_rsp(&r);
            }
            return;
        }
    }

    /* ───── всё остальное — RAW ───── */
    if (s_log_on) {
        APP("RX [len=%u] ", (unsigned)flen);
        for (uint16_t i = 0; i < flen; i++) APP("%02X ", fr[i]);
        APP(" (RAW)\r\n");
        FLUSH();
    }
    c_raw++;

#undef FLUSH
#undef APP
}

/* ───────── init ───────── */
void svc_bus_sniffer_init(void)
{
    lls_frame_reset();
    s_raw_len   = 0;
    s_raw_t     = 0;
    s_t_prev    = 0;
    s_last_addr = 0;
    s_q_head = s_q_tail = 0;
    c_req = c_rsp = c_ppp = c_raw = c_ore = 0;
}

/* ───────── положить собранный кадр в очередь (ISR) ───────── */
static void fr_push(const uint8_t *fr, uint16_t flen)
{
    uint8_t next = (uint8_t)((s_q_head + 1u) % LLS_Q_FRAMES);
    if (next == s_q_tail) {                 /* очередь полна */
        c_raw++;
        return;
    }
    memcpy(s_q[s_q_head], fr, flen);
    s_q_len[s_q_head] = flen;
    s_q_head = next;
}

/* сырой мусор складываем пометкой в очередь — так же, как кадр */
static void raw_push(const uint8_t *b, uint16_t n)
{
    if (!n) return;
    fr_push(b, n);
}

/* ───── доступ к журналу и счётчикам (для app / ui) ───── */
void     svc_bus_sniffer_log_set(uint8_t on) { s_log_on = on; }
uint8_t  svc_bus_sniffer_log_get(void)       { return s_log_on; }
uint8_t  svc_bus_sniffer_last_addr(void)     { return s_last_addr; }

uint32_t svc_bus_sniffer_c_req(void) { return c_req; }
uint32_t svc_bus_sniffer_c_rsp(void) { return c_rsp; }
uint32_t svc_bus_sniffer_c_ppp(void) { return c_ppp; }
uint32_t svc_bus_sniffer_c_raw(void) { return c_raw; }
uint32_t svc_bus_sniffer_c_ore(void) { return c_ore; }

/* ───────── ISR: приём байта ───────── */
void svc_bus_sniffer_rx_byte(uint8_t byte)
{
    /* при DE=1 слышим сами себя */
    if (HAL_GPIO_ReadPin(DE_GPIO_Port, DE_Pin) == GPIO_PIN_SET) return;

    /* 300 мкс после нашего TX — эхо */
    if (drv_lls485_in_echo_window()) return;

    if (__HAL_UART_GET_FLAG(&DRV_LLS485_UART, UART_FLAG_ORE)) {
        __HAL_UART_CLEAR_OREFLAG(&DRV_LLS485_UART);
        c_ore++;
    }

    s_t_prev = us_now();

    uint8_t r = lls_frame_feed(byte);

    if (r == LLS_FEED_FRAME) {
        const uint8_t *fr;
        uint16_t       flen;
        lls_frame_get(&fr, &flen);
        /* сырой мусор перед кадром сбрасываем отдельно */
        if (s_raw_len) { raw_push(s_raw, s_raw_len); s_raw_len = 0; }
        fr_push(fr, flen);
        lls_frame_reset();
    } else if (r == LLS_FEED_RAW) {
        if (s_raw_len < sizeof(s_raw)) s_raw[s_raw_len++] = byte;
        else {
            raw_push(s_raw, s_raw_len);       /* и начнём заново */
            s_raw_len = 0;
            s_raw[s_raw_len++] = byte;
        }
    }
}

/* ───────── такт: печать очереди и хвост недокадра ───────── */
void svc_bus_sniffer_poll(void)
{
    /* 1) напечатать всё, что собрал ISR */
    while (s_q_tail != s_q_head) {
        frame_print(s_q[s_q_tail], s_q_len[s_q_tail]);
        s_q_tail = (uint8_t)((s_q_tail + 1u) % LLS_Q_FRAMES);
    }

    /* 2) хвост RAW (байты вне кадра) печатаем по таймауту GAP */
    if (s_raw_len && (us_now() - s_raw_t) > LLS_GAP_US) {
        if (s_log_on) {
            log_printf("RX [RAW %u] ", (unsigned)s_raw_len);
            for (uint16_t i = 0; i < s_raw_len; i++) log_printf("%02X ", s_raw[i]);
            log_line("");
        }
        c_raw++;
        s_raw_len = 0;
    }
    if (s_raw_len) s_raw_t = us_now();
}

