/* svc_esp_bridge.h — канал ESP32 (USART3): кадр AA 55 + 6 байт + CRC8,
 * ACK/NAK, автозанятие адресов 7 и 8, подмена значений при молчании.
 *
 * Форматы приёма:
 *   esp bin — бинарные кадры 9 байт: AA 55 p0..p5 crc
 *   esp txt — HEX-строка "A4 45 00 1C 00 00\n", CRC считает мост
 *
 * Полезная нагрузка (6 байт):
 *   p0     → адрес 7, байт 3 ответа 3E (класс/вид/стеснённые/рыхление)
 *   p1..p2 → адрес 7, байты 4-5 ответа (ковшей с грунтом, мл. первым)
 *   p3     → адрес 8, байт 3 ответа (средний цикл/состояние)
 *   p4..p5 → адрес 8, байты 4-5 ответа (ковшей в самосвал, мл. первым)
 *
 * Режимы: в WORK кадры пишут в 7/8 и работает таймаут молчания;
 *         в DIAG кадры принимаются (ACK/счётчики), но таблицу не меняют.
 */
#ifndef SVC_ESP_BRIDGE_H
#define SVC_ESP_BRIDGE_H

#include "lls_common.h"

typedef enum {
    ESP_FMT_BIN = 0,   /* бинарные кадры (с ESP32) */
    ESP_FMT_TXT = 1,   /* HEX-строка (терминал) */
} esp_fmt_t;

void     svc_esp_bridge_init(void);

/* из ISR: только в кольцо, без разбора */
void     svc_esp_bridge_rx_byte(uint8_t b);

/* такт: разбор кольца, запись значений, ACK/NAK, контроль молчания */
void     svc_esp_bridge_poll(void);

/* вход в work: отсчёт молчания начинается заново */
void     svc_esp_bridge_arm(void);

/* выход из work: адресам 7 и 8 ставим «нет данных» ESP_SILENCE_* и src=MANUAL */
void     svc_esp_bridge_disarm(void);

/* формат приёма */
void     svc_esp_bridge_set_format(esp_fmt_t f);
esp_fmt_t svc_esp_bridge_get_format(void);
const char *svc_esp_bridge_fmt_name(void);

/* сколько ждём молчания ESP, прежде чем отдавать N=1 T=2 F=0 */
void     svc_esp_bridge_set_silence_ms(uint32_t ms);
uint32_t svc_esp_bridge_get_silence_ms(void);

/* время последнего валидного кадра (HAL_GetTick) и признак «молчит» */
uint32_t svc_esp_bridge_last_rx_ms(void);
uint8_t  svc_esp_bridge_is_silent(void);

/* счётчики */
uint32_t svc_esp_bridge_c_rx(void);       /* байтов принято */
uint32_t svc_esp_bridge_c_ok(void);       /* кадров разобрано */
uint32_t svc_esp_bridge_c_crc(void);      /* CRC не сошёлся */
uint32_t svc_esp_bridge_c_fmt(void);      /* ошибка формата / длины */
uint32_t svc_esp_bridge_c_ovf(void);      /* переполнение кольца RX */
uint32_t svc_esp_bridge_c_ack(void);
uint32_t svc_esp_bridge_c_nak(void);
uint32_t svc_esp_bridge_c_silence(void);  /* сколько раз сработал таймаут */

#endif /* SVC_ESP_BRIDGE_H */
