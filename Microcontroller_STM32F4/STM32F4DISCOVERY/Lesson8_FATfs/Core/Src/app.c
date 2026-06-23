/* app.c
 * Точки входа приложения.
 * Вызывается из main.c в USER CODE секциях.
 */

#include "app.h"
#include "pwm_adc.h"
#include "csv_log.h"
#include "gpio.h"
#include "usb_device.h"

/* Кнопка USER на STM32F4-Discovery — PA0, активна HIGH */
#define BTN_PORT   GPIOA
#define BTN_PIN    GPIO_PIN_0

/* -------------------------------------------------------------------------*/

void app_init(void)
{
    /* 1. Запускаем TIM5(мкс), TIM10(PWM), TIM3(энкодер) */
    pwm_adc_init();

    /* 2. Форматируем RAM-диск, пишем заголовок
     *    USB ещё НЕ запущен → RAMDisk[] свободен                */
    if (csv_log_init() != 0)
    {
        while (1)
        {
            HAL_GPIO_TogglePin(LD5_GPIO_Port, LD5_Pin);  /* красный = ошибка */
            HAL_Delay(200);
        }
    }

    /* 3. Захватываем 2000 точек с шагом 500 мкс (~1 секунда) */
    csv_log_capture();

    /* 4. Закрываем файл (flush в RAMDisk[]) */
    csv_log_close();

    /* 5. Поднимаем USB — хост увидит готовый FAT с файлом */
    MX_USB_DEVICE_Init();

    /* 6. Синий LED = всё готово */
    HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
}

/* -------------------------------------------------------------------------*/

void app_update(void)
{
    /* Энкодер → PWM → ADC → UART */
    pwm_adc_update();

    /* --- Кнопка USER: перезапись файла ---------------------------------- */
    if (HAL_GPIO_ReadPin(BTN_PORT, BTN_PIN) == GPIO_PIN_SET)
    {
        HAL_Delay(50);   /* антидребезг */

        if (HAL_GPIO_ReadPin(BTN_PORT, BTN_PIN) == GPIO_PIN_SET)
        {
            /* Ждём отпускания кнопки */
            while (HAL_GPIO_ReadPin(BTN_PORT, BTN_PIN) == GPIO_PIN_SET) {}
            HAL_Delay(20);

            /* Гасим синий LD6 — начинаем перезапись */
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_RESET);

            /* Зажигаем оранжевый LD3 — сигнализируем начало захвата данных */
            HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET);

            /* Перезаписываем файл новыми данными.
             * csv_log_refresh() самостоятельно останавливает USB перед
             * записью и поднимает его снова после — ручное управление
             * USB disconnect/reconnect не требуется. */
            csv_log_refresh();

            /* Гасим оранжевый LD3 — захват завершён */
            HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_RESET);

            /* Синий LD6 — файл готов, можно читать с ПК */
            HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET);
        }
    }
}


