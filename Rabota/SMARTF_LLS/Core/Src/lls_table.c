/* lls_table.c — состояние адресов. Без HAL_UART и без печати. */
#include "lls_table.h"
#include "app_config.h"

lls_value_t lls_vals[LLS_COUNT] = {
    {  100, 15,  30, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  200, 25,  60, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  300, 35,  90, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  400, 45, 120, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  500, 55, 150, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  600, 65, 180, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  700, 75, 210, LLS_ST_EMPTY, LLS_SRC_NONE },
    {  800, 85, 240, LLS_ST_EMPTY, LLS_SRC_NONE },
};

static uint32_t s_busy_ms[LLS_COUNT];

void lls_table_init(void)
{
    for (uint8_t i = 0; i < LLS_COUNT; i++) {
        lls_vals[i].state = LLS_ST_EMPTY;
        lls_vals[i].src   = LLS_SRC_NONE;
        s_busy_ms[i] = 0;
    }
}

lls_value_t *lls_table_get(uint8_t addr)
{
    if (addr < LLS_ADDR_FIRST || addr > LLS_ADDR_LAST) return 0;
    return &lls_vals[addr - LLS_ADDR_FIRST];
}

void lls_table_set_src(uint8_t addr, lls_src_t src)
{
    lls_value_t *v = lls_table_get(addr);
    if (v) v->src = src;
}

lls_src_t lls_table_get_src(uint8_t addr)
{
    lls_value_t *v = lls_table_get(addr);
    return v ? v->src : LLS_SRC_NONE;
}

void lls_table_mark_busy(uint8_t addr)
{
    if (addr < LLS_ADDR_FIRST || addr > LLS_ADDR_LAST) return;
    uint8_t i = (uint8_t)(addr - LLS_ADDR_FIRST);
    s_busy_ms[i] = HAL_GetTick();
    /* адрес реально занят, даже если мы на нём тоже отвечаем */
    if (lls_vals[i].state != LLS_ST_OURS) lls_vals[i].state = LLS_ST_BUSY;
}

uint8_t lls_table_is_recent_busy(uint8_t addr)
{
    if (addr < LLS_ADDR_FIRST || addr > LLS_ADDR_LAST) return 0;
    uint8_t  i = (uint8_t)(addr - LLS_ADDR_FIRST);
    return (uint8_t)(s_busy_ms[i] != 0 &&
                     (HAL_GetTick() - s_busy_ms[i]) < LLS_BUSY_TIMEOUT_MS);
}

void lls_table_set_enabled(uint8_t addr, uint8_t on)
{
    lls_value_t *v = lls_table_get(addr);
    if (!v) return;
    uint8_t i = (uint8_t)(addr - LLS_ADDR_FIRST);

    if (on) {
        /* если адрес недавно отвечал — не выдаём его за наш */
        v->state = lls_table_is_recent_busy(addr) ? LLS_ST_BUSY : LLS_ST_OURS;
        if (v->state == LLS_ST_OURS) v->src = LLS_SRC_MANUAL;
    } else {
        v->state = LLS_ST_EMPTY;
        v->src   = LLS_SRC_NONE;
        s_busy_ms[i] = 0;
    }
}

void lls_table_set_all_enabled(uint8_t on)
{
    for (uint8_t i = 0; i < LLS_COUNT; i++) {
        if (lls_vals[i].state == LLS_ST_BUSY) continue;  /* живой датчик не трогаем */
        lls_vals[i].state = on ? LLS_ST_OURS : LLS_ST_EMPTY;
        lls_vals[i].src   = on ? LLS_SRC_MANUAL : LLS_SRC_NONE;
        if (!on) s_busy_ms[i] = 0;
    }
}

void lls_table_set_value(uint8_t addr, uint16_t N, int8_t T, uint8_t F)
{
    lls_value_t *v = lls_table_get(addr);
    if (!v) return;
    v->N = N; v->T = T; v->F = F;
    v->src = LLS_SRC_MANUAL;            /* значение задано вручную */
}

void lls_table_set_value_esp(uint8_t addr, uint16_t N, int8_t T, uint8_t F)
{
    lls_value_t *v = lls_table_get(addr);
    if (!v) return;
    if (v->state == LLS_ST_BUSY) return;   /* живой датчик не перебиваем */
    v->N = N; v->T = T; v->F = F;
    v->src = LLS_SRC_ESP;
    if (v->state == LLS_ST_EMPTY) v->state = LLS_ST_OURS;
}

uint8_t lls_table_expire_busy(uint32_t now_ms)
{
    uint8_t changed = 0;
    for (uint8_t i = 0; i < LLS_COUNT; i++) {
        if (lls_vals[i].state == LLS_ST_BUSY &&
            (now_ms - s_busy_ms[i]) > (LLS_BUSY_TIMEOUT_MS + LLS_BUSY_GUARD_MS)) {
            lls_vals[i].state = LLS_ST_EMPTY;
            lls_vals[i].src   = LLS_SRC_NONE;
            changed = 1;
        }
    }
    return changed;
}
