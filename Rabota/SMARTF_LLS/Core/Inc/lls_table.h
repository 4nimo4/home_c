/* lls_table.h — таблица адресов 1..8: значения и состояние */
#ifndef LLS_TABLE_H
#define LLS_TABLE_H

#include "lls_common.h"
#include "app_config.h"

extern lls_value_t lls_vals[LLS_COUNT];

void    lls_table_init(void);
void    lls_table_set_enabled(uint8_t addr, uint8_t on);
void    lls_table_set_all_enabled(uint8_t on);
void    lls_table_set_value(uint8_t addr, uint16_t N, int8_t T, uint8_t F);

/* запись от моста ESP32: ставит src=ESP, не трогает живой датчик */
void    lls_table_set_value_esp(uint8_t addr, uint16_t N, int8_t T, uint8_t F);

/* владелец адреса */
void    lls_table_set_src(uint8_t addr, lls_src_t src);
lls_src_t lls_table_get_src(uint8_t addr);

lls_value_t *lls_table_get(uint8_t addr);        /* NULL, если адрес вне 1..8 */

/* отметки «адрес отвечал на шине» — ставит сниффер, читает таблица */
void    lls_table_mark_busy(uint8_t addr);
uint8_t lls_table_is_recent_busy(uint8_t addr);

/* таймаут BUSY: возвращает 1, если что-то переведено в EMPTY */
uint8_t lls_table_expire_busy(uint32_t now_ms);

#endif /* LLS_TABLE_H */
