/* ui_cmd_app.c — переключение режима работы */
#include "ui_cmd_app.h"
#include "ui_console.h"
#include "app_mode.h"
#include "svc_bus_sniffer.h"
#include <string.h>

uint8_t ui_cmd_app_exec(const char *cmd)
{
    if (strcmp(cmd, "mode")) return 0;

    char *arg = strtok(NULL, " \t");
    if (!arg) {
        cmd_print("\r\n[?] mode %s", app_mode_name());
        return 1;
    }
    if (!strcmp(arg, "diag")) {
        app_mode_set(APP_MODE_DIAG);
        cmd_print("\r\n[OK] mode diag (сниффер + эмулятор)");
    } else if (!strcmp(arg, "work")) {
        app_mode_set(APP_MODE_WORK);
        cmd_print("\r\n[OK] mode work (мост ESP32 -> LLS)");
    } else {
        cmd_print("\r\n[ERR] mode diag|work");
    }
    return 1;
}


