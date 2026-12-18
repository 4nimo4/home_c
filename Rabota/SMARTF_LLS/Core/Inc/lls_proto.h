/* lls_proto.h — чистые функции протокола: CRC, длины, разбор/сборка кадров */
#ifndef LLS_PROTO_H
#define LLS_PROTO_H

#include "lls_common.h"

uint8_t  lls_crc8(const uint8_t *data, uint32_t len);

/* длина ответа по коду команды (0 — неизвестная) */
uint16_t lls_rsp_len_by_cmd(uint8_t cmd);

/* старая проверка «весь кадр уже в буфере» — оставлена для контртестов */
uint16_t lls_rsp_check(const uint8_t *fr, uint16_t flen, uint16_t start);
uint8_t  lls_req_check(const uint8_t *fr, uint16_t flen, uint16_t i);

/* ───── сборка кадра по байту (state machine) ─────
 * Возвращает: LLS_FEED_NONE — байт съеден, кадра ещё нет;
 *             LLS_FEED_FRAME — кадр собран целиком;
 *             LLS_FEED_RAW  — байт не относится к кадру (RAW).
 * После LLS_FEED_FRAME забрать байты через lls_frame_get().
 */
#define LLS_FEED_NONE   0
#define LLS_FEED_FRAME  1
#define LLS_FEED_RAW    2

uint8_t  lls_frame_feed(uint8_t b);
void     lls_frame_get(const uint8_t **buf, uint16_t *len);
void     lls_frame_reset(void);
uint16_t lls_frame_expected(void);      /* для диагностики, больше не рулит разбором */

/* собрать 9-байтовый ответ в buf; вернуть 1 при успехе */
uint8_t  lls_rsp_build(uint8_t *buf, const lls_rsp_req_t *r);

/* кадр PPP: 7E ... 7E */
uint8_t  lls_is_ppp(const uint8_t *fr, uint16_t flen);

#endif /* LLS_PROTO_H */
