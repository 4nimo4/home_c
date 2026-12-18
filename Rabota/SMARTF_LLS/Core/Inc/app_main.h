/* app_main.h */

#ifndef APP_MAIN_H
#define APP_MAIN_H

#include "main.h"

void app_init(void);
void app_poll(void);

void app_hal_rx_cplt(UART_HandleTypeDef *huart);
void app_hal_tx_cplt(UART_HandleTypeDef *huart);
void app_hal_error(UART_HandleTypeDef *huart);

#endif /* APP_MAIN_H */
