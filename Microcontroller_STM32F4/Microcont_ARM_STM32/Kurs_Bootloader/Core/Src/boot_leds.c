/*
 * boot_leds.c
 *
 *  Created on: 10 нояб. 2026 г.
 *      Author: mikhail
 */
#include "boot_leds.h"

static void led_write(uint16_t pin, int on)
{
    /* Активный высокий: on == 1 → SET на пине */
    HAL_GPIO_WritePin(GPIOD, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void BootLed_Init(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOD_CLK_ENABLE();


    g.Pin   = BOOT_LED_ALL;
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD, &g);

    /* Стартовое состояние: все выключены */
    HAL_GPIO_WritePin(GPIOD, BOOT_LED_ALL, GPIO_PIN_RESET);

    /* Немедленно — зелёный «я в загрузчике» */
    led_write(BOOT_LED_GREEN_PIN, 1);
}

void BootLed_AllOff(void)
{
    HAL_GPIO_WritePin(GPIOD, BOOT_LED_ALL, GPIO_PIN_RESET);
}

void BootLed_Set(GPIO_TypeDef *port, uint16_t pin, int on)
{
    HAL_GPIO_WritePin(port, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void BootLed_Blink(uint16_t pin, uint32_t on_ms)
{
    led_write(pin, 1);
    HAL_Delay(on_ms);
    led_write(pin, 0);
}

void BootLed_BlinkN(uint16_t pin, uint32_t on_ms, uint8_t n, uint32_t gap_ms)
{
    for (uint8_t i = 0; i < n; i++) {
        led_write(pin, 1);
        HAL_Delay(on_ms);
        led_write(pin, 0);
        if (i + 1 < n) { HAL_Delay(gap_ms); }
    }
}

void BootLed_OnReady(void)
{
    /* Включаем зелёный, остальные строго в OFF */
    HAL_GPIO_WritePin(GPIOD, BOOT_LED_ALL, GPIO_PIN_RESET);
    led_write(BOOT_LED_GREEN_PIN, 1);
}

void BootLed_EventOk(void)    { BootLed_Blink(BOOT_LED_ORANGE_PIN, 40); }
void BootLed_EventError(void) { BootLed_Blink(BOOT_LED_RED_PIN,    120); }
void BootLed_EventFlash(void) { BootLed_BlinkN(BOOT_LED_BLUE_PIN,  40, 2, 40); }
void BootLed_EventEof(void)   { BootLed_BlinkN(BOOT_LED_BLUE_PIN, 40, 6, 40); }


