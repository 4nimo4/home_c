/* csv_log.h
 * Запись данных ADC в CSV-файл на RAM-диске через FATfs.
 */

#ifndef CSV_LOG_H
#define CSV_LOG_H

#include "main.h"
#include "fatfs.h"

/* Параметры записи ----------------------------------------------------------*/
#define CSV_ROWS     2000    /* количество строк данных (каждая строка — среднее по 8 выборкам ADC) */
#define SAMPLE_US     500    /* интервал между строками, мкс (8-sample averaging period per row) */

/* Инициализация: mount + mkfs + open + запись заголовка --------------------*/
/* Возвращает 0 = OK, 1 = ошибка */
uint8_t csv_log_init(void);

/* Записать одну строку: время_мкс, voltage in V format X.XXX, delta_мкс, PWM% */
void csv_log_write_row(uint32_t time_us, uint32_t voltage_mv,
                       uint32_t delta_us, int16_t pwm_pct);

/* Записать 2000 строк с интервалом SAMPLE_US мкс (блокирующий вызов) -------*/
uint8_t csv_log_capture(void);

/* Закрыть файл (flush → RAMDisk[]) -----------------------------------------*/
void csv_log_close(void);

/* Сбросить состояние лога и переоткрыть файл для новой записи --------------*/
/* Возвращает 0 = OK, 1 = ошибка */
uint8_t csv_log_refresh(void);

#endif /* CSV_LOG_H */
