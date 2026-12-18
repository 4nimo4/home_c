/* lls_bus.c — очередь отложенных ответов, TX-очередь, send_response.
 * Печать и транспорт подставляются указателями (lls_bus_set_log / lls_bus_set_send). */
#include "lls_bus.h"
#include "lls_table.h"
#include "lls_proto.h"
#include "app_config.h"
#include "svc_bus_sniffer.h"
#include <stdio.h>

/* ───── подключаемые зависимости ───── */
static lls_send_fn s_send;
static lls_log_fn  s_log;

void lls_bus_set_send(lls_send_fn fn) { s_send = fn; }
void lls_bus_set_log(lls_log_fn fn)   { s_log  = fn; }

/* ───── очередь отложенных ответов ───── */
static lls_rsp_req_t    s_pend[LLS_PEND_Q];
static uint32_t         s_pend_tick[LLS_PEND_Q];
static volatile uint8_t s_pend_head, s_pend_tail;

/* ───── TX-очередь ───── */
static lls_rsp_req_t    s_txq[LLS_TXQ];
static volatile uint8_t s_txq_head, s_txq_tail;

static volatile uint8_t  s_tx_busy;
static volatile uint32_t s_tx_end_ms;

static uint32_t c_tx;

static void pend_push(const lls_rsp_req_t *r)
{
    uint8_t nxt = (uint8_t)((s_pend_head + 1u) % LLS_PEND_Q);
    if (nxt == s_pend_tail) return;
    s_pend[s_pend_head]      = *r;
    s_pend_tick[s_pend_head] = HAL_GetTick();
    s_pend_head = nxt;
}

static void txq_push(const lls_rsp_req_t *r)
{
    uint8_t nxt = (uint8_t)((s_txq_head + 1u) % LLS_TXQ);
    if (nxt == s_txq_tail) return;
    s_txq[s_txq_head] = *r;
    s_txq_head = nxt;
}

uint8_t lls_bus_pend_rsp(const lls_rsp_req_t *r)
{
    if (!lls_table_get(r->addr)) return 0;
    pend_push(r);
    return 1;
}

uint8_t lls_bus_request_tx(uint8_t addr, uint16_t N, int8_t T, uint8_t F)
{
    if (!lls_table_get(addr)) return 0;
    lls_rsp_req_t r = { addr, N, T, F };
    txq_push(&r);
    return 1;
}

/* ───── передача ───── */
static void send_response(const lls_rsp_req_t *r)
{
    uint8_t buf[LLS_RSP_LEN];
    lls_rsp_build(buf, r);

    s_tx_busy = 1;

    if (s_log && svc_bus_sniffer_log_get()) {          /* ← добавлено условие */
            char line[96];
            (void)snprintf(line, sizeof(line),
                "TX %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                buf[0], buf[1], buf[2], buf[3], buf[4],
                buf[5], buf[6], buf[7], buf[8]);
            s_log(line);
        }

    uint8_t ok = 0;
    if (s_send) ok = s_send(buf, LLS_RSP_LEN, LLS_TX_TIMEOUT_MS);

    s_tx_busy   = 0;
    s_tx_end_ms = HAL_GetTick();
    if (ok) c_tx++;                          /* ← только при успехе */
}

/* ───── API ───── */
void lls_bus_init(void)
{
    lls_table_init();
    s_pend_head = s_pend_tail = 0;
    s_txq_head  = s_txq_tail  = 0;
    s_tx_busy   = 0;
    s_tx_end_ms = 0;
    c_tx        = 0;
}

uint8_t  lls_bus_tx_active(void)   { return s_tx_busy; }
uint32_t lls_bus_last_tx_ms(void)  { return s_tx_end_ms; }
uint32_t lls_bus_c_tx(void)        { return c_tx; }

/* ───── такт ───── */
void lls_bus_poll(void)
{
    uint32_t now = HAL_GetTick();

    while (s_pend_tail != s_pend_head) {
        uint8_t t = s_pend_tail;
        if ((now - s_pend_tick[t]) < LLS_RSP_DELAY_MS) break;

        lls_rsp_req_t r = s_pend[t];
        s_pend_tail = (uint8_t)((s_pend_tail + 1u) % LLS_PEND_Q);

        lls_value_t *v = lls_table_get(r.addr);
        if (!v || v->state != LLS_ST_OURS) continue;
        txq_push(&r);
    }

    if (!s_tx_busy && s_txq_tail != s_txq_head) {
        uint8_t t = s_txq_tail;
        s_txq_tail = (uint8_t)((s_txq_tail + 1u) % LLS_TXQ);
        send_response(&s_txq[t]);
    }

    (void)lls_table_expire_busy(now);
}
