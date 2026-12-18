/* app_config.h — единственное место для таймингов, размеров и адресов проекта */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ───── шина LLS ───── */
#define LLS_ADDR_FIRST        1
#define LLS_ADDR_LAST         8
#define LLS_COUNT             (LLS_ADDR_LAST - LLS_ADDR_FIRST + 1)

#define LLS_REQ_LEN           4
#define LLS_RSP_LEN           9

#define LLS_REQ_HDR           0x31
#define LLS_RSP_HDR           0x3E
#define LLS_FUNC              0x06
#define LLS_PPP_FLAG          0x7E
#define LLS_PPP_ESC           0x7D

/* ───── тайминги (мс / мкс) ───── */
#define LLS_RSP_DELAY_MS      6U        /* задержка ответа эмулятора */
#define LLS_BUSY_GUARD_MS     20U       /* запас к таймауту BUSY */
#define LLS_BUSY_TIMEOUT_MS   15000U    /* сколько помним «адрес занят» */
#define LLS_TX_LAST_MS        8U
#define LLS_TX_TIMEOUT_MS     100U      /* таймаут блокирующей передачи */
#define LLS_ECHO_GUARD_US     300U      /* подавление эха своего TX */
#define LLS_GAP_US            600U      /* пауза = граница кадра */


/* ───── размеры буферов и очередей ───── */
#define LLS_FRAME_MAX         128
#define LLS_Q_FRAMES          8         /* очередь собранных кадров для печати */
#define LLS_PEND_Q            4         /* очередь отложенных ответов */
#define LLS_TXQ               4         /* очередь кадров на передачу */

/* ───── канал ESP32 (USART3) ───── */
#define ESP_FRAME_HDR0        0xAA
#define ESP_FRAME_HDR1        0x55
#define ESP_PAYLOAD_LEN       6
#define ESP_FRAME_LEN         9         /* AA 55 + 6 + CRC */
#define ESP_ACK               0x06
#define ESP_NAK               0x15
#define ESP_SILENCE_MS        120000UL   /* 120 с = 6 интервалов по 20 с */

#define ESP_ADDR_D1           7
#define ESP_ADDR_D2           8
#define ESP_LINE_LEN          64
#define ESP_RXQ               64
#define ESP_SILENCE_N         0     /* 0 — не бывает у настоящих датчиков (N7 растёт от 69) */
#define ESP_SILENCE_T         (-128)  /* 2 минуты без кадров → «нет данных» на 7/8 */
#define ESP_SILENCE_F         0         /* байт 6 = 00 */
		/* 6 байт = 12 hex-цифр; 16 — с запасом на пробелы между парами */
#define ESP_TXT_MIN_LEN  12

/* ───── диагностика ───── */
#define LLS_STAT_PERIOD_MS    30000U
#define LLS_SCAN_DEFAULT_MS   3000U
#define LLS_LOG_LINE_MAX      420

#endif /* APP_CONFIG_H */

