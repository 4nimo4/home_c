/* drv_esp3.c — USART3 (PD8 TX / PD9 RX), скорость и пины из MX_USART3_UART_Init */
#include "drv_esp3.h"
#include "usart.h"

static uint8_t s_rx_byte;

void drv_esp3_start_rx(void)
{
    HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1);
}

void drv_esp3_init(void) { drv_esp3_start_rx(); }

uint8_t  drv_esp3_last_byte(void)   { return s_rx_byte; }
uint8_t *drv_esp3_rx_byte_ptr(void) { return &s_rx_byte; }

HAL_StatusTypeDef drv_esp3_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    return HAL_UART_Transmit(&huart3, (uint8_t *)buf, len, timeout_ms);
}


