/* app.h
 * Точки входа приложения — вызываются из main.c.
 */

#ifndef APP_H
#define APP_H

/* Инициализация: PWM, ADC, TIM5, FATfs, CSV-запись -------------------------*/
/* Вызвать в USER CODE BEGIN 2, ДО MX_USB_DEVICE_Init() */
void app_init(void);

/* Главный цикл: энкодер → PWM → ADC → UART ---------------------------------*/
/* Вызвать внутри while(1) */
void app_update(void);

#endif /* APP_H */

