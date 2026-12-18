/*
 * queue.h
 *
 *  Created on: Jun 29, 2026
 *      Author: mikhail
 */

#ifndef INC_QUEUE_H_
#define INC_QUEUE_H_

#include "stdint.h"

#define QUEUE_SIZE 16  // размер очереди (степень двойки — удобно)

typedef struct
{
    int buffer[QUEUE_SIZE];  // буфер данных
    int head;                // индекс записи
    int tail;                // индекс чтения
    int count;               // количество элементов
} queue_t;

// API очереди
void queue_init(queue_t *q);
int  queue_push(queue_t *q, int value);          // добавить элемент, вернуть 1 если OK
int  queue_pop(queue_t *q);                      // извлечь элемент
int  queue_has_new_data(queue_t *q);             // есть ли данные в очереди
int  queue_is_full(queue_t *q);                  // очередь полна?
int  queue_remove(queue_t *q, int value);        // удалить элемент по значению, вернуть 1 если OK
void queue_clear(queue_t *q);                    // очистить всю очередь

#endif /* INC_QUEUE_H_ */
