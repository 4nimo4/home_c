/**
  ******************************************************************************
  * @file    st7735.h
   Низкоуровневый драйвер TFT ST7735 128x160 через SPI2.
  *
  * Подключение платы:
  *   PB13 — SPI2_SCK, PB15 — SPI2_MOSI;
  *   PB6  — TFT_CS, PC5 — TFT_RST, PC7 — TFT_DC;
  *   PB0  — TFT_LED, активный уровень HIGH.
  *
  * Драйвер предоставляет минимальные операции: инициализация, пиксель,
  * заливка прямоугольника/экрана и вывод ASCII-строки шрифтом 6x8.
  ******************************************************************************
  */

#ifndef ST7735_H
#define ST7735_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ST7735_WIDTH    128u
#define ST7735_HEIGHT   160u

/* Цвета в формате RGB565, используемом контроллером ST7735. */
#define ST7735_BLACK    0x0000u
#define ST7735_WHITE    0xFFFFu
#define ST7735_RED      0xF800u
#define ST7735_GREEN    0x07E0u
#define ST7735_BLUE     0x001Fu
#define ST7735_YELLOW   0xFFE0u
#define ST7735_CYAN     0x07FFu
#define ST7735_MAGENTA  0xF81Fu
#define ST7735_ORANGE   0xFD20u

/* Макросы управления служебными линиями TFT. CS и RST активны низким уровнем;
   DC = 0 выбирает команду, DC = 1 выбирает поток графических данных. */
#define TFT_CS_LOW()    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET)
#define TFT_CS_HIGH()   HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET)
#define TFT_RST_LOW()   HAL_GPIO_WritePin(GPIOC, GPIO_PIN_5, GPIO_PIN_RESET)
#define TFT_RST_HIGH()  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_5, GPIO_PIN_SET)
#define TFT_DC_CMD()    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_RESET)
#define TFT_DC_DATA()   HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_SET)

/* Команды ST7735, применяемые текущим минимальным драйвером. */
#define ST7735_NOP      0x00u  /* Нет операции: команда-заглушка. */
#define ST7735_SWRESET  0x01u  /* Программный сброс контроллера дисплея. */
#define ST7735_SLPOUT   0x11u  /* Выход из спящего режима; после команды нужна задержка. */
#define ST7735_NORON    0x13u  /* Включение нормального режима отображения. */
#define ST7735_INVOFF   0x20u  /* Отключение инверсии цветов. */
#define ST7735_INVON    0x21u  /* Включение инверсии цветов. */
#define ST7735_DISPOFF  0x28u  /* Выключение отображения без отключения питания контроллера. */
#define ST7735_DISPON   0x29u  /* Включение отображения содержимого видеопамяти. */
#define ST7735_CASET    0x2Au  /* Задание начальной и конечной координат столбцов X. */
#define ST7735_RASET    0x2Bu  /* Задание начальной и конечной координат строк Y. */
#define ST7735_RAMWR    0x2Cu  /* Начало записи цветовых данных в видеопамять дисплея. */
#define ST7735_MADCTL   0x36u  /* Направление адресации, зеркальное отражение и порядок RGB/BGR. */
#define ST7735_COLMOD   0x3Au  /* Выбор формата цветовых данных, обычно RGB565 = 16 бит. */
#define ST7735_FRMCTR1  0xB1u  /* Настройка частоты кадров в нормальном режиме. */
#define ST7735_PWCTR1   0xC0u  /* Основная настройка внутренних цепей питания дисплея. */
#define ST7735_PWCTR2   0xC1u  /* Дополнительная настройка питания и усилителей. */
#define ST7735_VMCTR1   0xC5u  /* Настройка напряжения общего электрода VCOM. */
#define ST7735_GMCTRP1  0xE0u  /* Таблица гамма-коррекции для положительного напряжения. */
#define ST7735_GMCTRN1  0xE1u  /* Таблица гамма-коррекции для отрицательного напряжения. */

/* Инициализирует контроллер ST7735 в портретной RGB565-конфигурации. */
void ST7735_Init(void);

/* Заполняет весь экран указанным RGB565-цветом. */
void ST7735_FillScreen(uint16_t color);

/* Заполняет прямоугольную область указанным RGB565-цветом. */
void ST7735_FillRect(uint16_t x, uint16_t y,
                     uint16_t w, uint16_t h, uint16_t color);

/* Рисует один пиксель, если его координаты находятся в границах экрана. */
void ST7735_DrawPixel(uint16_t x, uint16_t y, uint16_t color);

/**
 * Выводит ASCII-строку встроенным шрифтом 6x8.
 * x, y Координаты левого верхнего угла.
 * str Нуль-терминированная ASCII-строка.
 * fg Цвет символов RGB565.
 * bg Цвет фона RGB565.
 * size Масштаб: 1 — 6x8, 2 — 12x16 и так далее.
 */
void ST7735_WriteString(uint16_t x, uint16_t y,
                        const char *str,
                        uint16_t fg, uint16_t bg,
                        uint8_t size);

#ifdef __cplusplus
}
#endif

#endif /* ST7735_H */
