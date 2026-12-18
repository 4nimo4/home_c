/* ui_console.h — консоль USART1 (CH340): приём строки, печать, диспетчер */
#ifndef UI_CONSOLE_H
#define UI_CONSOLE_H

#include "main.h"

#define UI_CMD_LINE_LEN   64

void     ui_console_init(UART_HandleTypeDef *huart_cmd);
void     ui_console_poll(void);

void     cmd_print(const char *fmt, ...);
void     cmd_print_ready(void);

/* для ISR — по образцу drv_lls485 */
uint8_t  cmd_get_byte(void);
uint8_t *cmd_rx_byte_ptr(void);
void     cmd_rx_isr(uint8_t b);

#endif /* UI_CONSOLE_H */
