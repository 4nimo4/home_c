/* drv_lls485.c — USART2 (PA2 TX / PA3 RX) + DE на PA1.
 * Содержимое lls_uart_send() перенесено без изменения логики. */
#include "drv_lls485.h"
#include "usart.h"

static uint8_t          s_rx_byte;
static volatile uint32_t s_tx_end_us;

/* ───── DWT ───── */
static uint32_t s_us_per_tick;

void drv_dwt_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_us_per_tick = SystemCoreClock / 1000000U;
    if (s_us_per_tick == 0) s_us_per_tick = 1;
}

uint32_t us_now(void)
{
    return DWT->CYCCNT / s_us_per_tick;
}

uint32_t drv_lls485_tx_end_us(void) { return s_tx_end_us; }

uint8_t drv_lls485_in_echo_window(void)
{
    return (uint8_t)((us_now() - s_tx_end_us) < DRV_LLS485_ECHO_US);
}

/* ───── init ───── */
void drv_lls485_init(void)
{
    uint32_t p = s_us_per_tick;
    drv_dwt_init();
    (void)p;

    HAL_GPIO_WritePin(DE_GPIO_Port, DE_Pin, GPIO_PIN_RESET);
    s_tx_end_us = 0;
    drv_lls485_start_rx();
}

/* ───── передача ───── */
HAL_StatusTypeDef drv_lls485_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    UART_HandleTypeDef *h = &DRV_LLS485_UART;
    HAL_StatusTypeDef st;

    /* RX-IT держит RxState, но gState свободен; AbortReceive возвращает его в READY */
    HAL_UART_AbortReceive(h);

    /* DE вверх ДО первого старт-бита */
    HAL_GPIO_WritePin(DE_GPIO_Port, DE_Pin, GPIO_PIN_SET);

    /* Сброс TC от прошлой передачи — иначе while(TC) проскочит сразу */
    __HAL_UART_CLEAR_FLAG(h, UART_FLAG_TC);

    st = HAL_UART_Transmit(h, (uint8_t *)buf, len, timeout_ms);

    /* Ждём физического окончания кадра, но не вечно */
    uint32_t t0 = HAL_GetTick();
    while (__HAL_UART_GET_FLAG(h, UART_FLAG_TC) == RESET) {
        if ((HAL_GetTick() - t0) > timeout_ms) break;
    }

    /* DE вниз только после TC */
    HAL_GPIO_WritePin(DE_GPIO_Port, DE_Pin, GPIO_PIN_RESET);

    /* всё, что придёт в ближайшие 300 мкс — эхо фронта RO */
    s_tx_end_us = us_now();

    /* Вернуть приём */
    drv_lls485_start_rx();

    return st;
}

void drv_lls485_start_rx(void)
{
    UART_HandleTypeDef *h = &DRV_LLS485_UART;
    if (HAL_UART_Receive_IT(h, &s_rx_byte, 1) != HAL_OK) {
        h->RxState = HAL_UART_STATE_READY;
        HAL_UART_Receive_IT(h, &s_rx_byte, 1);
    }
    __HAL_UART_ENABLE_IT(h, UART_IT_RXNE);
}

uint8_t  drv_lls485_last_byte(void)    { return s_rx_byte; }
uint8_t *drv_lls485_rx_byte_ptr(void)  { return &s_rx_byte; }


