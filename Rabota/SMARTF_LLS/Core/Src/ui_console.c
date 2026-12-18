/* ui_console.c — приём строки и печать в USART1; разбор команд — ui_cmd_diag/app */
#include "ui_console.h"
#include "ui_cmd_diag.h"
#include "ui_cmd_app.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>

static UART_HandleTypeDef *s_huart;
static uint8_t            s_rx_byte;
static char               s_line[UI_CMD_LINE_LEN];
static volatile uint16_t  s_len;
static volatile uint8_t   s_ready;

void cmd_print(const char *fmt, ...)
{
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0 || !s_huart) return;
    if (n > (int)sizeof(buf) - 1) n = (int)sizeof(buf) - 1;
    HAL_UART_Transmit(s_huart, (uint8_t *)buf, (uint16_t)n, 200);
}

void cmd_print_ready(void)
{
    if (!s_huart) return;
    HAL_UART_Transmit(s_huart, (uint8_t *)"\r\n> ", 4, 200);
}

uint8_t  cmd_get_byte(void)    { return s_rx_byte; }
uint8_t *cmd_rx_byte_ptr(void) { return &s_rx_byte; }

void cmd_rx_isr(uint8_t c)
{
    if (!s_huart) return;

    if (c == '\r' || c == '\n') {
        if (s_len > 0) { s_line[s_len] = 0; s_len = 0; s_ready = 1; }
    } else if (c >= 32 && c < 127) {
        if (s_len < UI_CMD_LINE_LEN - 1) s_line[s_len++] = (char)c;
        HAL_UART_Transmit(s_huart, &c, 1, 10);   /* эхо */
    }

    HAL_UART_Receive_IT(s_huart, &s_rx_byte, 1);
}

void ui_console_init(UART_HandleTypeDef *huart_cmd)
{
    s_huart  = huart_cmd;
    s_len    = 0;
    s_ready  = 0;
    s_rx_byte = 0;

    HAL_UART_Receive_IT(s_huart, &s_rx_byte, 1);
    __HAL_UART_ENABLE_IT(s_huart, UART_IT_RXNE);

    cmd_print("\r\n=== LLS console (USART1 PB6/PB7) ===\r\n");
    cmd_print("help - список команд\r\n");
    cmd_print_ready();
}

void ui_console_poll(void)
{
    if (!s_ready) return;

    char line[UI_CMD_LINE_LEN];
    memcpy(line, s_line, sizeof(line));
    s_ready = 0;

    char *cmd = strtok(line, " \t");
    if (!cmd) { cmd_print_ready(); return; }
    for (char *p = cmd; *p; ++p) *p = (char)tolower((unsigned char)*p);

    if (ui_cmd_app_exec(cmd))   { cmd_print_ready(); return; }
    if (ui_cmd_diag_exec(cmd))  { cmd_print_ready(); return; }

    cmd_print("\r\n[ERR] неизвестная команда: %s", cmd);
    cmd_print_ready();
}


