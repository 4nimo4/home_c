/* ui_cmd_diag.c — команды: on/off/set/status/scan/log/esp/stats/help
 * Живой датчик (BUSY) занять нельзя — force отключён.
 * В work адреса 7 и 8 заняты ESP32 — менять нельзя, только наблюдать. */
#include "ui_cmd_diag.h"
#include "ui_console.h"
#include "svc_addr_emulator.h"
#include "svc_bus_sniffer.h"
#include "app_mode.h"
#include "svc_esp_bridge.h"
#include "lls_table.h"
#include "lls_bus.h"
#include "app_config.h"
#include "log.h"
#include <string.h>
#include <stdlib.h>

static int parse_addr(const char *s, uint8_t *a)
{
    if (!s || !*s) return 0;
    char *end = NULL;
    long v = strtol(s, &end, 0);
    if (end == s || (end && *end) || v < LLS_ADDR_FIRST || v > LLS_ADDR_LAST) return 0;
    *a = (uint8_t)v;
    return 1;
}

/* в work адреса 7 и 8 заняты ESP32 — менять нельзя, только наблюдать */
static int addr_locked(uint8_t a)
{
    if (app_mode_get() == APP_MODE_WORK && a >= ESP_ADDR_D1) {
        cmd_print("\r\n[ERR] адрес %u в work занят ESP32", (unsigned)a);
        return 1;
    }
    return 0;
}

static const char *st_name(lls_state_t s)
{
    switch (s) {
    case LLS_ST_EMPTY: return "empty";
    case LLS_ST_BUSY:  return "busy";
    case LLS_ST_OURS:  return "ours";
    default:           return "???";
    }
}

static const char *src_name(lls_src_t s)
{
    switch (s) {
    case LLS_SRC_MANUAL: return "man";
    case LLS_SRC_ESP:    return "esp";
    default:             return "-";
    }
}

static void print_value(uint8_t a)
{
    lls_value_t *v = lls_table_get(a);
    if (!v) return;
    cmd_print("\r\n[OK] %u: %s(%s), N=%u T=%d F=%u", a, st_name(v->state),
              src_name(v->src), (unsigned)v->N, (int)v->T, (unsigned)v->F);
}

static void print_esp_state(void)
{
    if (app_mode_get() != APP_MODE_WORK) {
        cmd_print("   (diag)");
    } else {
        cmd_print("   %s", svc_esp_bridge_is_silent() ? "silence" : "live");
    }
}

static void print_status(void)
{
    cmd_print("\r\n addr  st     src    N      T    F\r\n");
    for (uint8_t i = 0; i < LLS_COUNT; i++) {
        uint16_t a = (uint16_t)(i + LLS_ADDR_FIRST);
        cmd_print("  %u   %-5s  %-3s %6u %4d %4u",
                  a, st_name(lls_vals[i].state), src_name(lls_vals[i].src),
                  (unsigned)lls_vals[i].N, (int)lls_vals[i].T,
                  (unsigned)lls_vals[i].F);
        if (a >= ESP_ADDR_D1) print_esp_state();
        cmd_print("\r\n");
    }
}

static void do_help(void)
{
    cmd_print("\r\n status              таблица: адрес, состояние, источник, N, T, F");
    cmd_print("\r\n                     EMPTY  — свободен");
    cmd_print("\r\n                     OURS   — эмулирует эта плата");
    cmd_print("\r\n                     BUSY   — отвечает живой датчик");
    cmd_print("\r\n                     src: man — вручную (set/on), esp — от ESP32");

    cmd_print("\r\n on <a>              включить эмуляцию (EMPTY -> OURS)");
    cmd_print("\r\n                     на адресе BUSY не работает никогда");
    cmd_print("\r\n off <a>|all         выключить (живые датчики не трогает)");
    cmd_print("\r\n                     a:          адрес датчика (1..8)");

    cmd_print("\r\n set <a>=N,T,F       значения для эмуляции");
    cmd_print("\r\n                     <a>  — подставить адрес, 1..8");
    cmd_print("\r\n                     N    — uint16, 0..65535 (сырое значение N)");
    cmd_print("\r\n                     T    — int8, -128..127  (температура, можно минус)");
    cmd_print("\r\n                     F    — uint8, 0..255    (ёмкость датчика - не использовать)");
    cmd_print("\r\n                     Примеры:");
    cmd_print("\r\n                       set 5=500          — только N, T/F прежние");
    cmd_print("\r\n                       set 5=500,55       — N и T, F прежний");
    cmd_print("\r\n                       set 5=500,55,150   — все три значения");

    cmd_print("\r\n scan                слушать шину 3 с и показать занятые/свободные");

    cmd_print("\r\n log on|off          RX/TX в лог, не зависит от mode");
    cmd_print("\r\n                     on:  печать строк RX/TX, обмен и счётчики идут");
    cmd_print("\r\n                     off: печать выключена, обмен и счётчики идут дальше");

    cmd_print("\r\n mode diag|work      режим приложения");
    cmd_print("\r\n                     diag: ручной контур (сниффер, эмулятор, set),");
    cmd_print("\r\n                           кадры ESP32 принимаются, но 7/8 не меняют");
    cmd_print("\r\n                     work: мост ESP32 -> LLS, 7/8 заняты ESP32,");
    cmd_print("\r\n                           set/on/off на 7/8 запрещены");
    cmd_print("\r\n                     выход из work: 7/8 -> N=%u T=%d F=%u (src=NONE)",
           (unsigned)ESP_SILENCE_N, (int)ESP_SILENCE_T, (unsigned)ESP_SILENCE_F);

    cmd_print("\r\n stats               счётчики шины");
    cmd_print("\r\n  REQ     — кадров запроса 31 xx 06 crc");
    cmd_print("\r\n  RSP     — ответов 3E xx ..., увиденных на шине");
    cmd_print("\r\n  TX      — кадров, отправленных нашей платой");
    cmd_print("\r\n  PPP     — кадров 7E .. 7E (модем на шине)");
    cmd_print("\r\n  RAW     — байтов вне кадра");
    cmd_print("\r\n  ORE     — переполнений USART2 (должно быть 0)");
    cmd_print("\r\n  LOG_OVF — потерянных строк лога (должно быть 0)");

    cmd_print("\r\n esp bin|hex|stats   формат кадров от ESP32 (USART3)");
    cmd_print("\r\n                     bin:   AA 55 + 6 байт + CRC (с ESP32)");
    cmd_print("\r\n                     hex:   HEX-строка 'A4 45 00 1C 00 00' (терминал)");
    cmd_print("\r\n                     раскладка 6 байт: N7(мл.первым), T7, N8(мл.первым), T8");
    cmd_print("\r\n                     stats: счётчики моста");
    cmd_print("\r\n                     при молчании %u с → N=%u T=%d F=%u на адресах 7 и 8",
          (unsigned)(svc_esp_bridge_get_silence_ms() / 1000u),
          (unsigned)ESP_SILENCE_N, (int)ESP_SILENCE_T, (unsigned)ESP_SILENCE_F);
}

uint8_t ui_cmd_diag_exec(const char *cmd)
{
    if (!strcmp(cmd, "help")) { do_help(); return 1; }

    if (!strcmp(cmd, "on")) {
            char *arg = strtok(NULL, " \t");
            uint8_t a;

            if (arg && !strcmp(arg, "force")) {
                cmd_print("\r\n[ERR] force отключён: живой датчик занять нельзя");
                return 1;
            }
            if (!parse_addr(arg, &a)) { cmd_print("\r\n[ERR] адрес 1..8"); return 1; }
            if (addr_locked(a)) return 1;
            if (!svc_emul_enable(a)) {
                cmd_print("\r\n[ERR] адрес %u занят живым датчиком — занять нельзя",
                          (unsigned)a);
                return 1;
            }
            print_value(a);
            return 1;
        }

    if (!strcmp(cmd, "off")) {
        char *arg = strtok(NULL, " \t");
        if (arg && !strcmp(arg, "all")) {
            svc_emul_disable_all();
            if (app_mode_get() == APP_MODE_WORK)
                cmd_print("\r\n[OK] все ВЫКЛ (7 и 8 заняты ESP32, живые датчики не тронуты)");
            else
                cmd_print("\r\n[OK] все ВЫКЛ (живые датчики не тронуты)");
            return 1;
        }
        uint8_t a;
        if (!parse_addr(arg, &a)) { cmd_print("\r\n[ERR] адрес или all"); return 1; }
        if (addr_locked(a)) return 1;
        lls_value_t *v = lls_table_get(a);
        if (v && v->state == LLS_ST_BUSY) {
            cmd_print("\r\n[ERR] адрес %u — живой датчик, не трогаем", (unsigned)a);
            return 1;
        }
        svc_emul_disable(a);
        print_value(a);
        return 1;
    }

    if (!strcmp(cmd, "set")) {
        char *arg = strtok(NULL, " \t");
        if (!arg) { cmd_print("\r\n[ERR] формат: set 2=1234,20,90"); return 1; }
        char *eq = strchr(arg, '=');
        if (!eq) { cmd_print("\r\n[ERR] нужен '='"); return 1; }
        *eq = 0;
        uint8_t a;
        if (!parse_addr(arg, &a)) { cmd_print("\r\n[ERR] адрес 1..8"); return 1; }
        if (addr_locked(a)) return 1;

        lls_value_t *v = lls_table_get(a);
        if (v && v->state == LLS_ST_BUSY) {
            cmd_print("\r\n[ERR] адрес %u — живой датчик, set запрещён", (unsigned)a);
            return 1;
        }

        /* если указано только N — T и F остаются прежними */
        uint16_t N = v ? v->N : 0;
        int8_t   T = v ? v->T : 0;
        uint8_t  F = v ? v->F : 0;

        char *p = eq + 1;
        N = (uint16_t)strtoul(p, &p, 10);
        if (*p == ',') T = (int8_t)strtol(p + 1, &p, 10);
        if (*p == ',') F = (uint8_t)strtoul(p + 1, &p, 10);
        svc_emul_set_value(a, N, T, F);
        print_value(a);
        return 1;
    }

    if (!strcmp(cmd, "status") || !strcmp(cmd, "dump")) { print_status(); return 1; }

    if (!strcmp(cmd, "scan")) {
        cmd_print("\r\n[..] слушаю шину 3 с...\r\n");
        svc_emul_scan(LLS_SCAN_DEFAULT_MS);
        return 1;
    }

    if (!strcmp(cmd, "log")) {
        char *arg = strtok(NULL, " \t");
        if (!arg) {
            cmd_print("\r\n[?] log %s", app_mode_log_get() ? "on" : "off");
        } else if (!strcmp(arg, "on")) {
            app_mode_log_set(1);
            cmd_print("\r\n[OK] log on");
        } else if (!strcmp(arg, "off")) {
            app_mode_log_set(0);
            cmd_print("\r\n[OK] log off");
        } else {
            cmd_print("\r\n[ERR] log on|off");
        }
        return 1;
    }

    if (!strcmp(cmd, "esp")) {
        char *arg = strtok(NULL, " \t");
        if (!arg) {
            cmd_print("\r\n[?] esp %s, молчание=%uс, silent=%u",
                      svc_esp_bridge_fmt_name(),
                      (unsigned)(svc_esp_bridge_get_silence_ms() / 1000u),
                      (unsigned)svc_esp_bridge_is_silent());
        } else if (!strcmp(arg, "bin")) {
            svc_esp_bridge_set_format(ESP_FMT_BIN);
            cmd_print("\r\n[OK] esp bin -> Включен Режим приема строки BIN");
            cmd_print("\r\nПример строки BIN от ESP32 в USART3:");
            cmd_print("\r\nAA 55 24 66 00 17 00 00 CRC (руками не отправлять)");
            cmd_print("\r\nесли нужно отправить руками — только из bash:");
            cmd_print("\r\nprintf '\\xAA\\x55\\x24\\x66\\x00\\x17\\x00\\x00\\x1E' > /dev/ft232_2");
        } else if (!strcmp(arg, "hex")) {
            svc_esp_bridge_set_format(ESP_FMT_TXT);
            cmd_print("\r\n[OK] esp hex -> Включен Режим приема строки HEX");
            cmd_print("\r\n[OK]Пример строки HEX для терминала USART3 <-ESP32!!");
            cmd_print("\r\n24 66 00 17 00 00 + Enter");
            cmd_print("\r\n=N7:0x6624=26148 T7:0 | N8:0x0017=23 T8:0");
        } else if (!strcmp(arg, "stats")) {
            cmd_print("\r\nESP[%s] RX=%u OK=%u CRC=%u FMT=%u OVF=%u ACK=%u NAK=%u SIL=%u",
                      svc_esp_bridge_fmt_name(),
                      (unsigned)svc_esp_bridge_c_rx(), (unsigned)svc_esp_bridge_c_ok(),
                      (unsigned)svc_esp_bridge_c_crc(), (unsigned)svc_esp_bridge_c_fmt(),
                      (unsigned)svc_esp_bridge_c_ovf(), (unsigned)svc_esp_bridge_c_ack(),
                      (unsigned)svc_esp_bridge_c_nak(), (unsigned)svc_esp_bridge_c_silence());
        } else {
            cmd_print("\r\n[ERR] esp bin|hex|stats");
        }
        return 1;
    }

    if (!strcmp(cmd, "stats")) {
        cmd_print("\r\nREQ=%u RSP=%u TX=%u PPP=%u RAW=%u ORE=%u LOG_OVF=%u",
                  (unsigned)svc_bus_sniffer_c_req(), (unsigned)svc_bus_sniffer_c_rsp(),
                  (unsigned)lls_bus_c_tx(),  (unsigned)svc_bus_sniffer_c_ppp(),
                  (unsigned)svc_bus_sniffer_c_raw(), (unsigned)svc_bus_sniffer_c_ore(),
                  (unsigned)log_overflows());
        return 1;
    }

    return 0;
}
