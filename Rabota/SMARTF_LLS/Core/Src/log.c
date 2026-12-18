/* log.c — кольцевой буфер байт + USART6 TX через DMA.
 * - из ISR пишем только в память (log_putb), UART не трогаем;
 * - DMA-передача запускается из log_kick() в контексте задачи/ISR,
 *   продолжение — по HAL_UART_TxCpltCallback -> log_tx_done().
 * Скорость 115200: один байт 87 мкс, кольцо 4 КБ = ~0.35 с запаса. */
#include "log.h"
#include <stdarg.h>
#include <string.h>

#define LOG_RING_SZ   4096u          /* степень двойки — маска вместо % */
#define LOG_RING_MASK (LOG_RING_SZ - 1u)

static UART_HandleTypeDef *huart_log;

static volatile uint8_t  ring[LOG_RING_SZ];
static volatile uint16_t r_head;      /* пишет ISR/задача */
static volatile uint16_t r_tail;      /* двигает log_tx_done() */
static volatile uint8_t  tx_busy;
static volatile uint32_t n_ovf;

/* ───── базовое: байт в кольцо ───── */
void log_putb(uint8_t c)
{
    uint16_t next = (uint16_t)((r_head + 1u) & LOG_RING_MASK);
    if (next == r_tail) {             /* переполнение — байт теряем */
        n_ovf++;
        return;
    }
    ring[r_head] = c;
    r_head = next;
}

/* ───── запуск DMA на всё, что накопилось ───── */
static void log_kick(void)
{
    if (!huart_log || tx_busy) return;

    uint16_t head = r_head;
    uint16_t tail = r_tail;
    if (head == tail) return;         /* пусто */

    /* кусок до конца буфера — DMA не умеет заворачивать */
    uint16_t len = (uint16_t)((head > tail) ? (head - tail)
                                            : (LOG_RING_SZ - tail));

    tx_busy = 1;
    if (HAL_UART_Transmit_DMA(huart_log, (uint8_t *)&ring[tail], len) != HAL_OK) {
        tx_busy = 0;                  /* не ушло — попробуем в следующий раз */
    }
}

void log_flush(void) { log_kick(); }

/* ───── от завершения DMA ───── */
void log_tx_done(void)
{
    /* сдвигаем tail на длину только что отправленного куска:
       определяем её так же, как выбирали в log_kick() */
    uint16_t head = r_head;
    uint16_t tail = r_tail;
    uint16_t len  = (uint16_t)((head > tail) ? (head - tail)
                                             : (LOG_RING_SZ - tail));

    r_tail = (uint16_t)((tail + len) & LOG_RING_MASK);
    tx_busy = 0;

    log_kick();                       /* если осталось в кольце — добить */
}

void log_init(UART_HandleTypeDef *h)
{
    huart_log = h;
    r_head = r_tail = 0;
    tx_busy = 0;
    n_ovf = 0;
}

uint32_t log_overflows(void) { return n_ovf; }

/* ───── строки ───── */
void log_line(const char *s)
{
    if (!s) return;
    while (*s) log_putb((uint8_t)*s++);
    log_putb('\r');
    log_putb('\n');
    log_kick();
}

/* ───── форматирование ───── */
void log_printf(const char *fmt, ...)
{
    if (!fmt) return;

    va_list ap;
    va_start(ap, fmt);

    while (*fmt) {
        if (*fmt != '%') { log_putb((uint8_t)*fmt++); continue; }
        fmt++;

        uint8_t zero_pad = 0, width = 0;
        if (*fmt == '0') { zero_pad = 1; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') {
            width = (uint8_t)(width * 10 + (uint8_t)(*fmt - '0'));
            fmt++;
        }
        if (*fmt == 'l') fmt++;

        if (*fmt == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            while (*s) log_putb((uint8_t)*s++);
        } else if (*fmt == 'u' || *fmt == 'd') {
            char    tmp[12];
            uint8_t n  = 0;
            int32_t v  = va_arg(ap, int32_t);
            uint8_t neg = (*fmt == 'd' && v < 0);
            uint32_t uv = neg ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
            do { tmp[n++] = (char)('0' + uv % 10u); uv /= 10u; } while (uv && n < 12);
            if (neg) log_putb('-');
            while (width > n) { log_putb(zero_pad ? '0' : ' '); width--; }
            while (n) log_putb((uint8_t)tmp[--n]);
        } else if (*fmt == 'x' || *fmt == 'X') {
            const char *hx = (*fmt == 'x') ? "0123456789abcdef"
                                           : "0123456789ABCDEF";
            uint32_t v = va_arg(ap, uint32_t);
            uint8_t  n = 1;
            for (uint32_t t = v; t >= 16u; t >>= 4) n++;
            if (width > n) n = width;
            for (int d = n - 1; d >= 0; d--) {
                uint8_t nib = (uint8_t)((v >> (d * 4)) & 0x0Fu);
                log_putb((uint8_t)hx[nib]);
            }
        } else if (*fmt == '%') {
            log_putb('%');
        }
        fmt++;
    }

    va_end(ap);
    log_kick();                       /* подтолкнуть DMA, если он спал */
}
