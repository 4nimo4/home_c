/* ui_cmd_diag.h — команды диагностики: on/off/set/status/scan/log/stats */
#ifndef UI_CMD_DIAG_H
#define UI_CMD_DIAG_H

#include <stdint.h>

uint8_t ui_cmd_diag_exec(const char *cmd);   /* 1 — команда распознана */

#endif /* UI_CMD_DIAG_H */
