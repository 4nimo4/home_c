/*
 * boot_leds.h
 *
 *  Created on: 10 нояб. 2026 г.
 *      Author: mikhail
 */
#ifndef BOOT_LEDS_H
#define BOOT_LEDS_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

/* По схеме MB997: PD12=LD4 Green, PD13=LD3 Orange, PD14=LD5 Red, PD15=LD6 Blue */
#define BOOT_LED_GREEN_PIN  GPIO_PIN_12   /* LD4 — «я в загрузчике» */
#define BOOT_LED_ORANGE_PIN GPIO_PIN_13   /* LD3 — ОК */
#define BOOT_LED_RED_PIN    GPIO_PIN_14   /* LD5 — ошибки */
#define BOOT_LED_BLUE_PIN   GPIO_PIN_15   /* LD6 — Flash */

#define BOOT_LED_ALL (BOOT_LED_RED_PIN | BOOT_LED_GREEN_PIN | \
                      BOOT_LED_ORANGE_PIN | BOOT_LED_BLUE_PIN)

/**
  * @brief Инициализация PD12..PD15 как push-pull output.
  *        Включить зелёный (мы в загрузчике), остальные погасить.
  */
void BootLed_Init(void);

/** Погасить все 4 LED (перед прыжком в приложение). */
void BootLed_AllOff(void);

/** Включить/выключить один LED. state: 0 = выкл, 1 = вкл. */
void BootLed_Set(GPIO_TypeDef *port, uint16_t pin, int on);

/**
  * @brief Вспышка: включить → подождать on_ms → выключить.
  *        Время подбирается так, чтобы глаза успевали заметить, но не
  *        тормозило приём: 30-80 мс — оптимально для потоковых строк.
  */
void BootLed_Blink(uint16_t pin, uint32_t on_ms);
void BootLed_BlinkN(uint16_t pin, uint32_t on_ms, uint8_t n, uint32_t gap_ms);

/** Комбинации по событию — чтобы не дублировать вызовы. */
void BootLed_OnReady(void);      /* зелёный ON, остальные OFF */
void BootLed_EventOk(void);      /* оранжевый: 1 вспышка 40 мс */
void BootLed_EventError(void);   /* красный: 1 вспышка 120 мс */
void BootLed_EventFlash(void);   /* синий: 2 вспышки по 40 мс */
void BootLed_EventEof(void);     /* оранжевый: 3 вспышки по 40 мс */

#endif /* BOOT_LEDS_H */
