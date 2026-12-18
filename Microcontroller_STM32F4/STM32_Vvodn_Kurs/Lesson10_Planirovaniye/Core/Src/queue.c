/*
 * queue.c
 *
 *  Created on: Jun 29, 2026
 *      Author: mikhail
 */
#include "queue.h"

// Инициализация очереди
void queue_init(queue_t *q)
{
    q->head  = 0;
    q->tail  = 0;
    q->count = 0;
}

// Проверка — есть ли данные
int queue_has_new_data(queue_t *q)
{
    return q->count > 0;
}

// Проверка — очередь полна?
int queue_is_full(queue_t *q)
{
    return q->count >= QUEUE_SIZE;
}

// Добавить элемент в очередь
int queue_push(queue_t *q, int value)
{
    if (queue_is_full(q))
        return 0;  // очередь полна, данные не добавлены

    q->buffer[q->head] = value;
    q->head = (q->head + 1) % QUEUE_SIZE;  // кольцевой буфер
    q->count++;
    return 1;
}

// Извлечь элемент из очереди
int queue_pop(queue_t *q)
{
    if (!queue_has_new_data(q))
        return -1;  // очередь пуста

    int value = q->buffer[q->tail];
    q->tail = (q->tail + 1) % QUEUE_SIZE;  // кольцевой буфер
    q->count--;
    return value;
}

// Удалить первый найденный элемент с заданным значением, сдвигая остальные
int queue_remove(queue_t *q, int value)
{
    if (!queue_has_new_data(q))
        return 0;  // очередь пуста, нечего удалять

    for (int i = 0; i < q->count; i++)
    {
        int idx = (q->tail + i) % QUEUE_SIZE;

        if (q->buffer[idx] == value)
        {
            // Сдвигаем все элементы после найденного на одну позицию назад
            for (int j = i; j < q->count - 1; j++)
            {
                int cur  = (q->tail + j)     % QUEUE_SIZE;
                int next = (q->tail + j + 1) % QUEUE_SIZE;
                q->buffer[cur] = q->buffer[next];
            }

            // Сдвигаем голову назад и уменьшаем счётчик
            q->head = (q->head - 1 + QUEUE_SIZE) % QUEUE_SIZE;
            q->count--;
            return 1;  // элемент найден и удалён
        }
    }

    return 0;  // элемент не найден
}

// Полностью очистить очередь
void queue_clear(queue_t *q)
{
    q->head  = 0;
    q->tail  = 0;
    q->count = 0;
}


