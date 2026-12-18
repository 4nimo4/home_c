/* svc_addr_emulator.c — on/off/set/scan. Печать — через ui_console. */
#include "svc_addr_emulator.h"
#include "svc_bus_sniffer.h"
#include "lls_table.h"
#include "lls_bus.h"
#include "app_config.h"
#include "ui_console.h"
#include <string.h>
#include <stdio.h>

void svc_emul_init(void) { /* таблицу инициализирует lls_bus_init() */ }

uint8_t svc_emul_enable(uint8_t addr)
{
    lls_value_t *v = lls_table_get(addr);
    if (!v) return 0;
    if (v->state == LLS_ST_BUSY) return 0;   /* живой датчик не занимаем */
    lls_table_set_enabled(addr, 1);
    return (uint8_t)(lls_table_get(addr)->state == LLS_ST_OURS);
}

void svc_emul_disable(uint8_t addr)     { lls_table_set_enabled(addr, 0); }
void svc_emul_disable_all(void)         { lls_table_set_all_enabled(0); }

void svc_emul_set_value(uint8_t addr, uint16_t N, int8_t T, uint8_t F)
{
    lls_table_set_value(addr, N, T, F);
}

/* ───── scan ───── */
static void append_addr(char *line, uint16_t *pos, uint8_t addr)
{
    char tmp[8];
    int  n = snprintf(tmp, sizeof(tmp), "%u ", (unsigned)addr);
    if (n <= 0) return;
    if (*pos + (uint16_t)n < 64) {
        memcpy(line + *pos, tmp, (size_t)n);
        *pos = (uint16_t)(*pos + n);
        line[*pos] = 0;
    }
}

void svc_emul_scan(uint32_t ms)
{
    uint32_t start = HAL_GetTick();
    uint32_t rx0 = svc_bus_sniffer_c_req() + svc_bus_sniffer_c_rsp();

    while ((HAL_GetTick() - start) < ms) {
        lls_bus_poll();
        svc_bus_sniffer_poll();
    }

    if ((svc_bus_sniffer_c_req() + svc_bus_sniffer_c_rsp()) == rx0) {
        cmd_print("SCAN: прибор не на связи (тишина %u мс)\r\n", (unsigned)ms);
        return;
    }

    char busy_line[64] = "", ours_line[64] = "", free_line[64] = "";
    uint16_t p_busy = 0, p_ours = 0, p_free = 0;

    for (uint8_t i = 0; i < LLS_COUNT; i++) {
        uint8_t a = (uint8_t)(i + LLS_ADDR_FIRST);
        switch (lls_vals[i].state) {
        case LLS_ST_OURS: append_addr(ours_line, &p_ours, a); break;
        case LLS_ST_BUSY: append_addr(busy_line, &p_busy, a); break;
        default:          append_addr(free_line, &p_free, a); break;
        }
    }

    cmd_print("SCAN: заняты датчиками: %s\r\n", busy_line[0] ? busy_line : "-");
    cmd_print("SCAN: заняты эмулятором: %s\r\n", ours_line[0] ? ours_line : "-");
    cmd_print("SCAN: свободны:          %s", free_line[0] ? free_line : "-");
}



