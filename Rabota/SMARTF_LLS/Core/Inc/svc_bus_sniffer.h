/* svc_bus_sniffer.h — пассивный приём и разбор кадров на шине LLS.
 * Это «режим диагностики»: видит всё, что передаётся на шине, включая наши TX. */
#ifndef SVC_BUS_SNIFFER_H
#define SVC_BUS_SNIFFER_H

#include "lls_common.h"

void     svc_bus_sniffer_init(void);

/* источник байта из drv_lls485: вызывается из HAL_UART_RxCpltCallback */
void     svc_bus_sniffer_rx_byte(uint8_t byte);

/* такт для таймаутов кадра и статистики */
void     svc_bus_sniffer_poll(void);

/* журнал RX/TX: 1 — печатать строки, 0 — только считать */
void     svc_bus_sniffer_log_set(uint8_t on);
uint8_t  svc_bus_sniffer_log_get(void);

/* последний адрес, к которому был запрос на шине (для src/esp32) */
uint8_t  svc_bus_sniffer_last_addr(void);

/* счётчики */
uint32_t svc_bus_sniffer_c_req(void);
uint32_t svc_bus_sniffer_c_rsp(void);
uint32_t svc_bus_sniffer_c_ppp(void);
uint32_t svc_bus_sniffer_c_raw(void);
uint32_t svc_bus_sniffer_c_ore(void);

#endif /* SVC_BUS_SNIFFER_H */
