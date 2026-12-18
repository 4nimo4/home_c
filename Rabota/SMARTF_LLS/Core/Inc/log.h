/* log.h — журнал в USART6 (PC6) через кольцевой буфер + DMA TX */
#ifndef LOG_H
#define LOG_H

#include "main.h"

void log_init(UART_HandleTypeDef *huart_log);

/* из ISR — только в память, никогда не ждёт UART */
void log_putb(uint8_t c);
void log_line(const char *s);

/* форматированная строка; из ISR лучше log_putb/log_line */
void log_printf(const char *fmt, ...);

/* вызывается из HAL_UART_TxCpltCallback */
void log_tx_done(void);

/* диагностика: сколько байт потеряно при переполнении кольца */
uint32_t log_overflows(void);

void log_flush(void);

#endif /* LOG_H */
