/* app_mode.c — режим и печать строк обмена независимы */
#include "app_mode.h"
#include "svc_bus_sniffer.h"
#include "svc_esp_bridge.h"
#include "lls_table.h"
#include "app_config.h"
#include "log.h"

static app_mode_t s_mode   = APP_MODE_DIAG;
static uint8_t    s_log_en = 1;

void app_mode_init(void)
{
    s_mode   = APP_MODE_DIAG;
    s_log_en = 1;
    svc_bus_sniffer_log_set(s_log_en);
}

void app_mode_set(app_mode_t m)
{
    app_mode_t prev = s_mode;
    s_mode = m;

    svc_bus_sniffer_log_set(s_log_en);

    if (prev == APP_MODE_WORK && m == APP_MODE_DIAG) {
        svc_esp_bridge_disarm();      /* ушли из моста: 7/8 -> нет данных, src=NONE */
    } else if (m == APP_MODE_WORK) {
        /* вход в мост: 7/8 отдаём ESP, если адрес не занят живым датчиком */
        lls_value_t *v7 = lls_table_get(ESP_ADDR_D1);
        lls_value_t *v8 = lls_table_get(ESP_ADDR_D2);
        if (v7 && v7->state != LLS_ST_BUSY) {
            v7->state = LLS_ST_OURS; v7->src = LLS_SRC_ESP;
            v7->N = ESP_SILENCE_N; v7->T = (int8_t)ESP_SILENCE_T; v7->F = ESP_SILENCE_F;
        }
        if (v8 && v8->state != LLS_ST_BUSY) {
            v8->state = LLS_ST_OURS; v8->src = LLS_SRC_ESP;
            v8->N = ESP_SILENCE_N; v8->T = (int8_t)ESP_SILENCE_T; v8->F = ESP_SILENCE_F;
        }
        svc_esp_bridge_arm();
    }

    log_printf("=== mode %s (log %s) ===\r\n",
               app_mode_name(), s_log_en ? "on" : "off");
}

void app_mode_log_set(uint8_t on)
{
    s_log_en = on ? 1 : 0;
    svc_bus_sniffer_log_set(s_log_en);
    log_printf("=== log %s ===\r\n", s_log_en ? "on" : "off");
}

uint8_t app_mode_log_get(void) { return s_log_en; }

app_mode_t  app_mode_get(void)     { return s_mode; }
uint8_t     app_mode_is_diag(void) { return (uint8_t)(s_mode == APP_MODE_DIAG); }

const char *app_mode_name(void)
{
    return (s_mode == APP_MODE_WORK) ? "work" : "diag";
}
