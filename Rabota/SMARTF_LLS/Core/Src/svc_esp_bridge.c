/* svc_esp_bridge.c — мост ESP32 → LLS.
 * Кадр (bin):  AA 55 p0 p1 p2 p3 p4 p5 CRC8(p0..p5)
 * Кадр (txt):  "24 66 00 17 00 00\n"
 * Раскладка 6 байт:  p0..p1 = N7 (мл. первым), p2 = T7,
 *                    p3..p4 = N8,            p5 = T8.
 * DIAG: кадры принимаются (ACK, счётчики), таблицу не меняют.
 * WORK: кадры пишут в 7/8; при молчании ESP_SILENCE_MS — «нет данных». */
#include "svc_esp_bridge.h"
#include "drv_esp3.h"
#include "lls_table.h"
#include "lls_proto.h"
#include "app_config.h"
#include "app_mode.h"
#include <string.h>

/* ───── кольцо RX (ISR пишет, poll читает) ───── */
static volatile uint8_t  s_q[ESP_RXQ];
static volatile uint16_t s_q_head, s_q_tail;
static volatile uint32_t c_rx, c_ovf;
static volatile uint8_t  s_q_ovf;

/* ───── автомат приёма bin ───── */
typedef enum { B_HDR0 = 0, B_HDR1, B_BODY } bin_st_t;
static bin_st_t  s_bin_st;
static uint8_t   s_bin_buf[ESP_FRAME_LEN];
static uint8_t   s_bin_len;

/* ───── автомат приёма txt ───── */
static char      s_txt[ESP_LINE_LEN];
static uint8_t   s_txt_len;
static uint32_t  s_txt_last_ms;

/* ───── состояние моста ───── */
static volatile esp_fmt_t s_fmt;
static uint32_t  s_last_rx_ms[2];
static volatile uint32_t c_ok, c_crc, c_fmt, c_ack, c_nak, c_silence;
static uint8_t   s_silent[2];
static uint32_t  s_silence_ms;

static void txt_finish(void);

static int8_t hex_nib(char c)
{
    if (c >= '0' && c <= '9') return (int8_t)(c - '0');
    if (c >= 'a' && c <= 'f') return (int8_t)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (int8_t)(c - 'A' + 10);
    return -1;
}

static void reply_ack(void)
{
    uint8_t b = ESP_ACK;
    (void)drv_esp3_send(&b, 1, LLS_TX_TIMEOUT_MS);
    c_ack++;
}

static void reply_nak(void)
{
    uint8_t b = ESP_NAK;
    (void)drv_esp3_send(&b, 1, LLS_TX_TIMEOUT_MS);
    c_nak++;
}

/* ───── принудительно «нет данных» на адресах 7 и 8 ───── */
static void set_silence_values(void)
{
    lls_value_t *v7 = lls_table_get(ESP_ADDR_D1);
    lls_value_t *v8 = lls_table_get(ESP_ADDR_D2);

    if (v7) { v7->N = ESP_SILENCE_N; v7->T = (int8_t)ESP_SILENCE_T; v7->F = ESP_SILENCE_F; }
    if (v8) { v8->N = ESP_SILENCE_N; v8->T = (int8_t)ESP_SILENCE_T; v8->F = ESP_SILENCE_F; }
}

/* ───── применение полезной нагрузки ───── */
static void apply_payload(const uint8_t p[ESP_PAYLOAD_LEN], uint32_t now)
{
    /* в DIAG кадр принимаем, но таблицу не трогаем */
    if (app_mode_get() != APP_MODE_WORK) {
        c_ok++;
        reply_ack();
        return;
    }

    /* раскладка: p0..p1 = N7 (LE), p2 = T7, p3..p4 = N8 (LE), p5 = T8 */
    uint16_t n1 = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    int8_t   t1 = (int8_t)p[2];
    uint16_t n2 = (uint16_t)p[3] | ((uint16_t)p[4] << 8);
    int8_t   t2 = (int8_t)p[5];

    lls_value_t *v7 = lls_table_get(ESP_ADDR_D1);
    lls_value_t *v8 = lls_table_get(ESP_ADDR_D2);
    if (!v7 || !v8) { c_fmt++; reply_nak(); return; }

    /* живой датчик на адресе — не перебиваем, но сообщаем ESP32 */
    if (v7->state == LLS_ST_BUSY || v8->state == LLS_ST_BUSY) {
        reply_nak();
        return;
    }

    lls_table_set_value_esp(ESP_ADDR_D1, n1, t1, 0);
    lls_table_set_value_esp(ESP_ADDR_D2, n2, t2, 0);

    /* данные пришли — сбрасываем молчание по обоим адресам */
    s_last_rx_ms[0] = now;
    s_last_rx_ms[1] = now;
    s_silent[0]    = 0;
    s_silent[1]    = 0;
    c_ok++;
    reply_ack();
}

static void on_frame(const uint8_t p[ESP_PAYLOAD_LEN])
{
    apply_payload(p, HAL_GetTick());
}

/* ───── bin: один байт ───── */
static void feed_bin(uint8_t b)
{
    switch (s_bin_st) {
    case B_HDR0:
        if (b == ESP_FRAME_HDR0) { s_bin_buf[0] = b; s_bin_len = 1; s_bin_st = B_HDR1; }
        return;

    case B_HDR1:
        if (b == ESP_FRAME_HDR1) { s_bin_buf[1] = b; s_bin_len = 2; s_bin_st = B_BODY; }
        else if (b == ESP_FRAME_HDR0) { s_bin_buf[0] = b; s_bin_len = 1; }
        else { s_bin_st = B_HDR0; s_bin_len = 0; }
        return;

    case B_BODY:
        s_bin_buf[s_bin_len++] = b;
        if (s_bin_len < ESP_FRAME_LEN) return;

        if (lls_crc8(&s_bin_buf[2], ESP_PAYLOAD_LEN) == s_bin_buf[ESP_FRAME_LEN - 1]) {
            on_frame(&s_bin_buf[2]);
        } else {
            c_crc++;
            reply_nak();
            uint8_t last = s_bin_buf[ESP_FRAME_LEN - 1];
            s_bin_len = 0;
            s_bin_st  = B_HDR0;
            if (last == ESP_FRAME_HDR0) feed_bin(last);
        }
        s_bin_len = 0;
        s_bin_st  = B_HDR0;
        return;
    }
}

/* ───── txt: сборка строки ───── */
static void feed_txt(uint8_t b)
{
    if (b == '\r' || b == '\n') { txt_finish(); return; }

    if (hex_nib((char)b) < 0 && b != ' ') return;

    if (s_txt_len < ESP_LINE_LEN - 1) {
        s_txt[s_txt_len++] = (char)b;
        s_txt_last_ms = HAL_GetTick();
    }
}

static void txt_finish(void)
{
    s_txt[s_txt_len] = 0;
    s_txt_last_ms = HAL_GetTick();

    if (s_txt_len == 0) return;

    uint8_t p[ESP_PAYLOAD_LEN];
    uint8_t n = 0;
    int8_t  half = -1;

    for (const char *s = s_txt; *s; s++) {
        int8_t v = hex_nib(*s);
        if (v < 0) continue;

        if (half < 0) half = v;
        else {
            if (n < ESP_PAYLOAD_LEN) p[n] = (uint8_t)((half << 4) | v);
            n++;
            half = -1;
        }
    }

    s_txt_len = 0;

    if (n != ESP_PAYLOAD_LEN) {          /* ровно 6 байт */
        c_fmt++;
        reply_nak();
        return;
    }

    on_frame(p);
}

/* ───── публичное API ───── */
void svc_esp_bridge_init(void)
{
    s_q_head = s_q_tail = 0;
    c_rx = c_ovf = 0;
    s_q_ovf = 0;

    s_bin_st  = B_HDR0;
    s_bin_len = 0;
    s_txt_len = 0;
    s_txt_last_ms = HAL_GetTick();

    s_fmt         = ESP_FMT_BIN;
    c_ok = c_crc = c_fmt = c_ack = c_nak = c_silence = 0;
    s_silence_ms  = ESP_SILENCE_MS;

    svc_esp_bridge_arm();
}

void svc_esp_bridge_rx_byte(uint8_t b)
{
    c_rx++;
    uint16_t next = (uint16_t)((s_q_head + 1u) % ESP_RXQ);
    if (next == s_q_tail) { c_ovf++; if (!s_q_ovf) s_q_ovf = 1; return; }
    s_q[s_q_head] = b;
    s_q_head = next;
}

void svc_esp_bridge_poll(void)
{
    while (s_q_tail != s_q_head) {
        uint8_t b = s_q[s_q_tail];
        s_q_tail = (uint16_t)((s_q_tail + 1u) % ESP_RXQ);
        if (svc_esp_bridge_get_format() == ESP_FMT_BIN) feed_bin(b);
        else                                            feed_txt(b);
    }
    s_q_ovf = 0;

    /* конец строки по паузе */
    if (s_txt_len > 0 && (HAL_GetTick() - s_txt_last_ms) > 100u) {
        if (s_txt_len >= ESP_TXT_MIN_LEN) txt_finish();
        else                              s_txt_len = 0;
    }

    /* контроль молчания — по каждому адресу отдельно, только в work */
    if (app_mode_get() != APP_MODE_WORK) return;

    uint32_t now = HAL_GetTick();
    static const uint8_t addr[2] = { ESP_ADDR_D1, ESP_ADDR_D2 };
    for (uint8_t a = 0; a < 2; a++) {
    	if (!s_silent[a] && (now - s_last_rx_ms[a]) >= s_silence_ms) {
    	            lls_value_t *v = lls_table_get(addr[a]);
    	            if (v && v->state != LLS_ST_BUSY) {
    	                v->N = ESP_SILENCE_N;
    	                v->T = (int8_t)ESP_SILENCE_T;
    	                v->F = ESP_SILENCE_F;
    	            }
    	            s_silent[a] = 1;
    	            c_silence++;
    	        }
    }
}

void svc_esp_bridge_arm(void)
{
    uint32_t t = HAL_GetTick();
    s_last_rx_ms[0] = s_last_rx_ms[1] = t;
    s_silent[0]     = s_silent[1]     = 1;   /* данных ещё нет */

    const uint8_t addr[2] = { ESP_ADDR_D1, ESP_ADDR_D2 };
    for (uint8_t i = 0; i < 2; i++) {
        lls_value_t *v = lls_table_get(addr[i]);
        if (v && v->state != LLS_ST_BUSY) {
            v->N = ESP_SILENCE_N;
            v->T = (int8_t)ESP_SILENCE_T;
            v->F = ESP_SILENCE_F;
        }
    }
}

void svc_esp_bridge_disarm(void)
{
	/* вышли из work: «нет данных» на 7 и 8, владелец — вручную (diag) */
	set_silence_values();
	lls_table_set_src(ESP_ADDR_D1, LLS_SRC_MANUAL);
	lls_table_set_src(ESP_ADDR_D2, LLS_SRC_MANUAL);
	svc_esp_bridge_arm();
}

void svc_esp_bridge_set_format(esp_fmt_t f)
{
	s_fmt = f;
	s_bin_st  = B_HDR0;
	s_bin_len = 0;
	s_txt_len = 0;
	s_txt_last_ms = HAL_GetTick();
	c_ok = c_crc = c_fmt = c_ack = c_nak = 0;
	c_silence = 0;
	s_silent[0] = s_silent[1] = 0;
}

esp_fmt_t  svc_esp_bridge_get_format(void) { return s_fmt; }
const char *svc_esp_bridge_fmt_name(void)
{
    return (s_fmt == ESP_FMT_BIN) ? "bin" : "hex";
}

void svc_esp_bridge_set_silence_ms(uint32_t ms)
{
    s_silence_ms = ms;
    s_silent[0]  = s_silent[1] = 0;
}

uint32_t svc_esp_bridge_get_silence_ms(void) { return s_silence_ms; }

uint32_t svc_esp_bridge_last_rx_ms(void)
{
    return (s_last_rx_ms[1] > s_last_rx_ms[0]) ? s_last_rx_ms[1] : s_last_rx_ms[0];
}

uint8_t svc_esp_bridge_is_silent(void)
{
    return (uint8_t)(s_silent[0] && s_silent[1]);
}

uint32_t svc_esp_bridge_c_rx(void)      { return c_rx; }
uint32_t svc_esp_bridge_c_ok(void)      { return c_ok; }
uint32_t svc_esp_bridge_c_crc(void)     { return c_crc; }
uint32_t svc_esp_bridge_c_fmt(void)     { return c_fmt; }
uint32_t svc_esp_bridge_c_ovf(void)     { return c_ovf; }
uint32_t svc_esp_bridge_c_ack(void)     { return c_ack; }
uint32_t svc_esp_bridge_c_nak(void)     { return c_nak; }
uint32_t svc_esp_bridge_c_silence(void) { return c_silence; }

