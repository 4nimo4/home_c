/* drv_esp3.h — USART3: линия к ESP32-S3, байтовый приём */
#ifndef DRV_ESP3_H
#define DRV_ESP3_H

#include "main.h"

void     drv_esp3_init(void);
void     drv_esp3_start_rx(void);
uint8_t  drv_esp3_last_byte(void);
uint8_t *drv_esp3_rx_byte_ptr(void);

/* передача в ESP32 (пока не используется) */
HAL_StatusTypeDef drv_esp3_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms);

#endif /* DRV_ESP3_H */
