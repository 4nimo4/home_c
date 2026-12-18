/* drv_lls485.h — транспорт линии LLS: USART2 (PA2 TX / PA3 RX) + DE на PA1 */
#ifndef DRV_LLS485_H
#define DRV_LLS485_H

#include "main.h"

#define DRV_LLS485_UART       huart2
#define DRV_LLS485_ECHO_US    300u   /* окно подавления эха собственного TX */

void              drv_lls485_init(void);
HAL_StatusTypeDef drv_lls485_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms);
void              drv_lls485_start_rx(void);

/* буфер приёма для HAL_UART_Receive_IT (1 байт) */
uint8_t  drv_lls485_last_byte(void);
uint8_t *drv_lls485_rx_byte_ptr(void);

/* последний TX: метка мкс и мс */
uint32_t drv_lls485_tx_end_us(void);
uint8_t  drv_lls485_in_echo_window(void);   /* 1 — сейчас идёт эхо, байт игнорировать */

/* DWT-таймер микросекунд */
void     drv_dwt_init(void);
uint32_t us_now(void);

#endif /* DRV_LLS485_H */
