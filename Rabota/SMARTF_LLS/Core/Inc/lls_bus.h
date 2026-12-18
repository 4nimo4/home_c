/* lls_bus.h — ядро обмена: очередь TX, диспетчер ответов, такты.
 * Единственный владелец DE и линии USART2 (через drv_lls485). */
#ifndef LLS_BUS_H
#define LLS_BUS_H

#include "lls_common.h"

/* шлюз в транспорт: реализует drv_lls485, слабая связь через указатель */
typedef uint8_t (*lls_send_fn)(const uint8_t *buf, uint16_t len, uint32_t timeout_ms);
typedef void (*lls_log_fn)(const char *s);

void     lls_bus_init(void);
void     lls_bus_poll(void);

/* запрос на передачу — от эмулятора, моста ESP32 или консоли */
uint8_t  lls_bus_request_tx(uint8_t addr, uint16_t N, int8_t T, uint8_t F);

/* отложенный ответ (с задержкой RSP_DELAY) — ставит сниффер при запросе к OURS */
uint8_t  lls_bus_pend_rsp(const lls_rsp_req_t *r);

void     lls_bus_set_send(lls_send_fn fn);
void     lls_bus_set_log(lls_log_fn fn);

uint8_t  lls_bus_tx_active(void);
uint32_t lls_bus_last_tx_ms(void);
uint32_t lls_bus_c_tx(void);

#endif /* LLS_BUS_H */
