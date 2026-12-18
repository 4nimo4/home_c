/* ===================== psu_display.c ===================== */
/*
 ******************************************************************************
 * Файл: psu_display.c
 *
 * Назначение:
 * Выводит рабочие и диагностические параметры регулируемого источника на
 * TFT ST7735. Модуль только читает состояние приложения и не вмешивается в
 * управление PWM, PID или токовую защиту.
 *
 * На экран поступают уже подготовленные данные:
 *   - g_vout_display    — отфильтрованное VOUT с UI-поправкой;
 *   - g_current_log_ma  — ток UI-ветви для TFT/UART;
 *   - g_current_fast_ma — быстрый IFAST для диагностики;
 *   - данные psu_pwm    — состояние PID, опорная точка, ошибка, CCR и ILIM.
 *
 * Экранное VOUT не является входом PID. Регулятор использует быстрый VPID;
 * оно показано отдельно в нижней строке, чтобы сравнивать тракт управления
 * с более спокойным значением, отображаемым пользователю.
 *
 * Отрисовка одного полного кадра разделена на DISPLAY_STEPS частей. Это
 * уменьшает максимальное время обмена SPI2 за один проход главного цикла.
 ******************************************************************************
 */

#include "psu_display.h"
#include "app.h"
#include "psu_adc.h"
#include "psu_pwm.h"
#include "st7735.h"
#include "tim.h"
#include <stdio.h>
#include <string.h>

/* Глобальные данные приложения, которые данный модуль только читает.
   Перед рисованием нового кадра они копируются в локальный снимок, поэтому
   строки одного кадра не смешивают значения разных моментов времени. */
extern float g_current_log_ma;
extern float g_target_voltage;
extern volatile uint32_t g_ms_counter;
extern TIM_HandleTypeDef htim1;
extern uint16_t g_vout_raw3;
extern uint16_t g_curr_raw1;
extern uint8_t g_fault_overcurrent;
extern uint32_t g_ccr_ff_last;

/* Номер следующей части кадра для вывода. После шага DISPLAY_STEPS - 1
   возвращается к нулю, и при следующем вызове берётся новый снимок данных. */
static uint8_t s_display_step = 0u;

/* Локальный снимок параметров, используемый на протяжении одного полного
   кадра TFT. Единицы с суффиксом _a — амперы, _v — вольты, _ms — миллисекунды. */
static float s_set_v;
static float s_vout_v;
static float s_current_a;
static float s_ifast_a;
static float s_ilim_a;
static float s_errset_v;
static uint32_t s_ccr;
static uint32_t s_ccr_ff;
static uint16_t s_raw3;
static uint16_t s_raw1;
static uint8_t s_oc;
static uint8_t s_fault;
static uint32_t s_time_ms;
static const char *s_pid;
static float s_pid_ref_v;
static float s_pid_error_v;
static float s_pid_vpid_v;


/* Назначение:
   Сохраняет согласованный локальный снимок всех параметров нового кадра TFT.

   Напряжение и ток UI-тракта используются только для отображения. Быстрые
   значения IFAST и VPID выводятся отдельно как диагностика работы управления.
   Ток из миллиампер переводится в амперы, поскольку на экране он показывается
   в А. CCR читается непосредственно из регистра сравнения TIM1.

   Если лимит тока не задан или равен нулю, для масштаба шкалы выбирается
   CURRENT_MAX_A. Это не изменяет реальный порог защиты.

   Входных параметров и возвращаемого значения нет. */
static void display_take_snapshot(void)
{
    /* Уставка, заданная энкодером. */
    s_set_v = g_target_voltage;

    /* VOUT прошёл UI-фильтр и косметическую поправку. Он не подменяет VPID. */
    s_vout_v = g_vout_display;

    /* UI-ток и быстрый ток в глобальных переменных хранятся в мА. */
    s_current_a = g_current_log_ma / 1000.0f;
    s_ifast_a = g_current_fast_ma / 1000.0f;

    /* Лимит используется исключительно для масштабирования жёлтой шкалы. */
    s_ilim_a = psu_pwm_get_current_limit_ma() / 1000.0f;
    if (s_ilim_a <= 0.0f)
    {
        s_ilim_a = CURRENT_MAX_A;
    }

    /* Разница уставки и экранного VOUT — диагностическая ERRSET, не EPID. */
    s_errset_v = s_set_v - s_vout_v;

    /* Фактически установленное значение сравнения ШИМ TIM1 CH1. */
    s_ccr = __HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1);

    /* Последнее табличное базовое CCRFF для сравнения с реальным CCR. */
    s_ccr_ff = g_ccr_ff_last;

    /* Сырые коды ADC полезны при настройке калибровки и поиске шумов. */
    s_raw3 = g_vout_raw3;
    s_raw1 = g_curr_raw1;

    /* Состояние защиты и аварии. */
    s_oc = psu_pwm_get_overcurrent_count();
    s_fault = g_fault_overcurrent;

    /* Время работы приложения, миллисекунды. */
    s_time_ms = g_ms_counter;

    /* Диагностические данные независимой логики PID в psu_pwm. */
    s_pid = psu_pwm_get_pid_status();
    s_pid_ref_v = psu_pwm_get_pid_reference_v();
    s_pid_error_v = psu_pwm_get_pid_error_v();
    s_pid_vpid_v = psu_pwm_get_pid_input_v();
}


/* Назначение:
   Рисует текстовое поле фиксированной длины и стирает остаток старого текста.

   Вход:
   x, y  — координаты левого верхнего угла, пиксели;
   text  — строка для вывода;
   chars — число знакомест поля;
   fg    — цвет символов RGB565;
   font  — масштаб шрифта ST7735.

   Строка дополняется пробелами до chars. Библиотека ST7735 рисует фон пробелов
   чёрным, поэтому хвост более длинной предыдущей надписи очищается локально,
   без FillRect() на всю строку и без заметной чёрной полосы.

   Возвращаемого значения нет. */
static void draw_field(uint16_t x, uint16_t y, const char *text,
                       uint8_t chars, uint16_t fg, uint8_t font)
{
    char field[32];

    /* Не допускаем выход форматируемой строки за пределы локального буфера. */
    if (chars >= sizeof(field))
    {
        chars = sizeof(field) - 1u;
    }

    /* Отрицательная ширина выравнивает текст влево и дополняет его пробелами. */
    snprintf(field, sizeof(field), "%*.*s", -(int)chars, (int)chars, text);

    ST7735_WriteString(x, y, field, fg, ST7735_BLACK, font);
}


/* Назначение:
   Рисует горизонтальный индикатор значения относительно заданного максимума.

   Вход:
   y       — вертикальная координата рамки, пиксели;
   value   — отображаемое значение;
   maximum — значение, соответствующее полной шкале;
   color   — цвет заполненной части RGB565.

   Значение предварительно ограничивается диапазоном 0...maximum. Сначала
   рисуются белая рамка и чёрная внутренняя область, затем цветное заполнение.
   Перерисовка затрагивает только область индикатора и не вызывает мерцания
   остальных строк экрана.

   Возвращаемого значения нет. */
static void draw_bar(uint16_t y, float value, float maximum, uint16_t color)
{
    uint16_t fill;

    /* Без положительного максимума масштаб шкалы не определён. */
    if (maximum <= 0.0f)
    {
        return;
    }

    if (value < 0.0f)
    {
        value = 0.0f;
    }

    if (value > maximum)
    {
        value = maximum;
    }

    /* Учитываем границу толщиной один пиксель с каждой стороны. */
    fill = (uint16_t)((value * (float)(BAR_W - 2u)) / maximum);

    /* Белая прямоугольная рамка. */
    ST7735_FillRect(BAR_X, y, BAR_W, 1u, ST7735_WHITE);
    ST7735_FillRect(BAR_X, y + BAR_H - 1u, BAR_W, 1u, ST7735_WHITE);
    ST7735_FillRect(BAR_X, y, 1u, BAR_H, ST7735_WHITE);
    ST7735_FillRect(BAR_X + BAR_W - 1u, y, 1u, BAR_H, ST7735_WHITE);

    /* Полностью очищаем внутреннюю часть от прежнего заполнения. */
    ST7735_FillRect(BAR_X + 1u, y + 1u, BAR_W - 2u, BAR_H - 2u, ST7735_BLACK);

    /* Рисуем новую заполненную часть только при ненулевой длине. */
    if (fill > 0u)
    {
        ST7735_FillRect(BAR_X + 1u, y + 1u, fill, BAR_H - 2u, color);
    }
}


/* Назначение:
   Инициализирует TFT ST7735, включает подсветку и очищает экран.

   Три короткие заливки красным, зелёным и синим служат первичной проверкой
   питания дисплея, SPI2, ориентации и корректности RGB565. В штатной работе
   тест повторно не запускается.

   Входных параметров и возвращаемого значения нет. */
void psu_display_init(void)
{
    ST7735_Init();

    /* Включаем подсветку TFT после инициализации контроллера. */
    HAL_GPIO_WritePin(TFT_LED_GPIO_Port, TFT_LED_Pin, GPIO_PIN_SET);
    HAL_Delay(50);

    /* Краткий визуальный тест дисплея. */
    ST7735_FillScreen(ST7735_RED);
    HAL_Delay(50);
    ST7735_FillScreen(ST7735_GREEN);
    HAL_Delay(50);
    ST7735_FillScreen(ST7735_BLUE);
    HAL_Delay(50);

    /* Рабочий фон интерфейса. */
    ST7735_FillScreen(ST7735_BLACK);

    /* Следующее обновление начнёт новый кадр и возьмёт снимок состояния. */
    s_display_step = 0u;
}


/* Назначение:
   Выводит очередную часть кадра состояния источника на TFT.

   В шаге 0 сохраняется локальный снимок. Шаги 0...9 рисуют отдельные строки
   и индикаторы: уставку/время, VOUT, шкалу VOUT, ток, шкалу тока, PID,
   быстрый ток и ILIM, CCR/аварию, RAW3/EPID и RAW1/VPID.

   После шага 9 счётчик сбрасывается. Следующий вызов берёт новый снимок,
   поэтому один полный кадр не смешивает показания разных моментов времени.

   Входных параметров и возвращаемого значения нет. */
void psu_display_update(void)
{
    char buf[32];
    uint32_t total_sec;

    /* Новый снимок создаётся только перед началом следующего полного кадра. */
    if (s_display_step == 0u)
    {
        display_take_snapshot();
    }

    switch (s_display_step)
    {
    case 0u:
        /* Верхняя строка: уставка энкодера и время работы в ЧЧ:ММ:СС. */
        total_sec = s_time_ms / 1000u;

        snprintf(buf, sizeof(buf), "SET %1.2fV", (double)s_set_v);
        draw_field(2u, 2u, buf, 11u, ST7735_CYAN, FONT_SMALL);

        snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu",
                 (unsigned long)((total_sec / 3600u) % 100u),
                 (unsigned long)((total_sec / 60u) % 60u),
                 (unsigned long)(total_sec % 60u));
        draw_field(70u, 2u, buf, 8u, ST7735_WHITE, FONT_SMALL);
        break;

    case 1u:
        /* Основное UI-напряжение VOUT: фильтрованное и скорректированное. */
        snprintf(buf, sizeof(buf), "V %1.3fV", (double)s_vout_v);
        draw_field(2u, 14u, buf, BIG_FIELD_CHARS, ST7735_GREEN, FONT_BIG);
        break;

    case 2u:
        /* Шкала VOUT относительно максимальной разрешённой уставки TARGET_MAX. */
        draw_bar(32u, s_vout_v, TARGET_MAX, ST7735_GREEN);
        break;

    case 3u:
        /* UI-ток для пользователя, в амперах. */
        snprintf(buf, sizeof(buf), "I %1.3fA", (double)s_current_a);
        draw_field(2u, 47u, buf, BIG_FIELD_CHARS, ST7735_YELLOW, FONT_BIG);
        break;

    case 4u:
        /* Шкала UI-тока относительно текущего программного ILIM. */
        draw_bar(65u, s_current_a, s_ilim_a, ST7735_YELLOW);
        break;

    case 5u:
        /* Статус PID. Если он активен, дополнительно видна захваченная PREF. */
        if ((s_pid != NULL) && (strcmp(s_pid, "ON") == 0))
        {
            snprintf(buf, sizeof(buf), "PID ON REF %1.3fV", (double)s_pid_ref_v);
        }
        else
        {
            snprintf(buf, sizeof(buf), "PID %s", (s_pid != NULL) ? s_pid : "?");
        }

        draw_field(2u, 82u, buf, SMALL_FIELD_CHARS, ST7735_WHITE, FONT_SMALL);

        /* ERRSET — разница уставки и экранного VOUT, не ошибка EPID. */
        snprintf(buf, sizeof(buf), "ERRSET %+.3f V", (double)s_errset_v);
        draw_field(2u, 92u, buf, SMALL_FIELD_CHARS, ST7735_WHITE, FONT_SMALL);
        break;

    case 6u:
        /* IFAST служит диагностике защиты, ILIM — текущий порог ограничения. */
        snprintf(buf, sizeof(buf), "IFAST %1.3f A", (double)s_ifast_a);
        draw_field(2u, 102u, buf, SMALL_FIELD_CHARS, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "ILIM  %1.3f A", (double)s_ilim_a);
        draw_field(2u, 112u, buf, SMALL_FIELD_CHARS, ST7735_WHITE, FONT_SMALL);
        break;

    case 7u:
        /* Реальное CCR, счётчик подтверждения перегрузки, CCRFF и авария. */
        snprintf(buf, sizeof(buf), "CCR %lu", (unsigned long)s_ccr);
        draw_field(2u, 122u, buf, 10u, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "OC %u/3", (unsigned)s_oc);
        draw_field(88u, 122u, buf, 6u, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "CCRFF %lu", (unsigned long)s_ccr_ff);
        draw_field(2u, 132u, buf, 11u, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "FAULT %u", (unsigned)s_fault);
        draw_field(82u, 132u, buf, 7u,
                   s_fault ? ST7735_RED : ST7735_WHITE, FONT_SMALL);
        break;

    case 8u:
        /* RAW3 позволяет видеть шум сырого канала напряжения.
           EP — реальная ошибка PID: PREF - VPID, здесь показана в мВ. */
        snprintf(buf, sizeof(buf), "RAW3 %u", (unsigned)s_raw3);
        draw_field(2u, 142u, buf, 13u, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "EP %+.0fmV", (double)(s_pid_error_v * 1000.0f));
        draw_field(72u, 142u, buf, 9u, ST7735_WHITE, FONT_SMALL);
        break;

    case 9u:
        /* RAW1 показывает шум токового входа.
           VPID — быстрое напряжение, фактически подаваемое в PID. */
        snprintf(buf, sizeof(buf), "RAW1 %u", (unsigned)s_raw1);
        draw_field(2u, 152u, buf, 13u, ST7735_WHITE, FONT_SMALL);

        snprintf(buf, sizeof(buf), "VPID%.3f", (double)s_pid_vpid_v);
        draw_field(64u, 152u, buf, 10u, ST7735_WHITE, FONT_SMALL);
        break;

    default:
        /* Защита на случай некорректного значения шага. */
        break;
    }

    /* Переходим к следующей части кадра. */
    ++s_display_step;

    if (s_display_step >= DISPLAY_STEPS)
    {
        s_display_step = 0u;
    }
}
