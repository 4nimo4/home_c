/* app_main.c — инициализация модулей и главный цикл. Всё остальное — в модулях. */
#include "main.h"
#include "usart.h"
#include "gpio.h"
#include "app_config.h"
#include "app_mode.h"
#include "drv_lls485.h"
#include "drv_esp3.h"
#include "lls_bus.h"
#include "lls_proto.h"
#include "lls_table.h"
#include "svc_bus_sniffer.h"
#include "svc_addr_emulator.h"
#include "svc_esp_bridge.h"
#include "ui_console.h"
#include "log.h"
#include <stdio.h>

/* ───── колбэк журнала для lls_bus ───── */
static void bus_log_line(const char *s) { log_line(s); }

/* ───── колбэк транспорта для lls_bus ───── */
static uint8_t bus_send(const uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    return (uint8_t)(drv_lls485_send(buf, len, timeout_ms) == HAL_OK);
}

void app_init(void)
{
    log_init(&huart6);
    log_printf("=== LLS app start (USART2 PA2/PA3, USART3 ESP32) ===\r\n");

    drv_lls485_init();
    drv_esp3_init();

    lls_bus_init();
    lls_bus_set_send(bus_send);
    lls_bus_set_log(bus_log_line);

    svc_bus_sniffer_init();
    svc_emul_init();
    svc_esp_bridge_init();

    ui_console_init(&huart1);
    app_mode_init();          /* по умолчанию DIAG, log on */
}

void app_poll(void)
{
    lls_bus_poll();           /* отложенные ответы, TX-очередь, таймауты BUSY */
    svc_bus_sniffer_poll();   /* хвост недооконченного кадра */
    svc_esp_bridge_poll();    /* канал ESP32 */

    static uint32_t s_next = 0;
    uint32_t now = HAL_GetTick();
    if (now >= s_next) {
        s_next = now + LLS_STAT_PERIOD_MS;
        log_printf("STAT: REQ=%u RSP=%u TX=%u PPP=%u RAW=%u ORE=%u\r\n",
                   (unsigned)svc_bus_sniffer_c_req(), (unsigned)svc_bus_sniffer_c_rsp(),
                   (unsigned)lls_bus_c_tx(),  (unsigned)svc_bus_sniffer_c_ppp(),
                   (unsigned)svc_bus_sniffer_c_raw(), (unsigned)svc_bus_sniffer_c_ore());
    }
}

/* ───── колбэки HAL: только маршрутизация байтов ───── */
void app_hal_rx_cplt(UART_HandleTypeDef *huart);
void app_hal_tx_cplt(UART_HandleTypeDef *huart);
void app_hal_error(UART_HandleTypeDef *huart);

void app_hal_rx_cplt(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        uint8_t b = drv_lls485_last_byte();
        svc_bus_sniffer_rx_byte(b);
        drv_lls485_start_rx();
    } else if (huart->Instance == USART1) {
        uint8_t b = cmd_get_byte();
        cmd_rx_isr(b);
        HAL_UART_Receive_IT(huart, cmd_rx_byte_ptr(), 1);
    } else if (huart->Instance == USART3) {
        uint8_t b = drv_esp3_last_byte();
        svc_esp_bridge_rx_byte(b);
        drv_esp3_start_rx();
    }
}

void app_hal_tx_cplt(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART6) log_tx_done();
}

void app_hal_error(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        if (huart->gState == HAL_UART_STATE_BUSY_TX) return;
        drv_lls485_start_rx();
    } else if (huart->Instance == USART1) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        if (huart->gState == HAL_UART_STATE_BUSY_TX) return;
        HAL_UART_Receive_IT(huart, cmd_rx_byte_ptr(), 1);
    } else if (huart->Instance == USART3) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        if (huart->gState == HAL_UART_STATE_BUSY_TX) return;
        drv_esp3_start_rx();
    }
}



