/**
 ******************************************************************************
 * @file    psu_pwm.h
 *
 * Назначение: управление CCR канала TIM1 и конечным автоматом PID/LOADFF.
 *
 * Модуль получает уставку, быстрое напряжение VPID и быстрый ток IFAST из
 * app.c. Пока PID не захвачен, CCR берётся только из ручной таблицы. После
 * захвата работа разделена на состояния FREEZE, LOAD и RETURN: шум сам по
 * себе не должен сдвигать CCR из исходной точки REFCCR.
 ******************************************************************************
 */
#ifndef PSU_PWM_H
#define PSU_PWM_H

#include "main.h"

/* Таблица содержит точки 0,00...12,00 В через 0,20 В: всего 61 значение. */
#define MANUAL_TABLE_SIZE 61u

/* Защита по быстрому току IFAST, мА.
   Выше 250 мА нужны три новых кадра АЦП подряд; 325 мА отключает ключ сразу. */
#define I_MAX_MA                250.0f /* Мксимальный рабочий диапазон по току. */
#define I_SOFT_LIMIT_FACTOR     0.80f  /* После 200 мА запрещается увеличивать CCR. */
#define I_HARD_TRIP_FACTOR      1.30f  /* 1,3 × 250 мА = 325 мА, мгновенная авария. */
#define I_SOFT_LIMIT_MA         (I_MAX_MA * I_SOFT_LIMIT_FACTOR)
#define I_HARD_TRIP_MA          (I_MAX_MA * I_HARD_TRIP_FACTOR)
#define I_TRIP_CONFIRM_SAMPLES  3u     /* Число подряд кадров для обычной отсечки. */

/* При уставке ниже VOUT_MIN_ACTIVE_V ключ закрыт. Значения CCR 1...9 также
   принудительно считаются нулём, чтобы избежать неопределённого открытия. */
#define VOUT_ON_TH_V     VOUT_MIN_ACTIVE_V
#define CCR_MIN_ACTIVE   10u

/* Шаг энкодера 0,20 В; 0,05 В достаточно, чтобы считать уставку изменённой
   и немедленно вернуть управление от PID к табличному CCRFF. */
#define TARGET_CHANGE_DV 0.05f

/* Время ожидания неподвижной уставки перед попыткой захвата PID. */
#define PID_STABLE_TIME_MS          5000u
/* Период вычисления PID; выполнять регулятор чаще не требуется. */
#define PID_CONTROL_PERIOD_MS       10u
/* Сила IIR-сглаживания VPID внутри PID: больше shift — сильнее фильтр. */
#define PID_VPID_IIR_SHIFT_DEFAULT  2u

/* Количество последовательных PID-кадров, подтверждающих физическое событие.
   В FREEZE нужны одновременно просадка напряжения и рост тока. */
#define PID_LOAD_CONFIRM_SAMPLES    5u
#define PID_UNLOAD_CONFIRM_SAMPLES  3u

/* Причина последней аварийной остановки по току. */
typedef enum
{
    PSU_FAULT_REASON_NONE = 0,     /* Аварии по току не было. */
    PSU_FAULT_REASON_OC_CONFIRM,   /* Ток > 250 мА подтверждён тремя кадрами. */
    PSU_FAULT_REASON_OC_HARD       /* Ток >= 325 мА: немедленная отсечка. */
} psu_fault_reason_t;

/* Одна калиброванная точка ручной характеристики силового каскада. */
typedef struct
{
    uint16_t ccr; /* Значение регистра сравнения TIM1, канал 1. */
    float vm_v;   /* Напряжение на нагрузке по мультиметру, В. */
    float im_a;   /* Ток нагрузки 110 Ом по измерению, А. */
} psu_manual_point_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Инициализирует ШИМ, таблицу, PID и внутренние счётчики модуля. */
void psu_pwm_init(void);

/* Выполняет один шаг управления по новому кадру ADC с номером adc_seq. */
void psu_pwm_update(uint32_t adc_seq);

/* Обновляет PD12...PD15 в соответствии с состоянием источника и CCR. */
void psu_pwm_led_sync(void);

/* Возвращает ближайшую точку ручной таблицы для заданной уставки, В. */
const psu_manual_point_t *psu_pwm_get_manual_point(float set_v);

/* Возвращает число подряд кадров с током выше обычного порога аварии. */
uint8_t psu_pwm_get_overcurrent_count(void);

/* Возвращает действующий порог тока, после которого CCR вверх не увеличивается. */
float psu_pwm_get_current_limit_ma(void);

/* Возвращает число миллисекунд, в течение которых уставка не менялась. */
uint16_t psu_pwm_get_stable_ticks(void);

/* Возвращает текстовое имя текущего состояния PID: WAIT/FREEZE/LOAD/RETURN. */
const char *psu_pwm_get_pid_status(void);

/* Возвращает захваченное опорное быстрое напряжение PREF, В. */
float psu_pwm_get_pid_reference_v(void);

/* Возвращает якорный CCR, захваченный вместе с PREF и IREF. */
float psu_pwm_get_pid_reference_ccr(void);

/* Возвращает текущее быстрое напряжение, используемое PID, VPID. */
float psu_pwm_get_pid_input_v(void);

/* Возвращает текущую ошибку PID: PREF минус VPID, В. */
float psu_pwm_get_pid_error_v(void);

/* Возвращает 1 один раз после предупреждения по току, затем сбрасывает флаг. */
uint8_t psu_pwm_take_overcurrent_warning(void);

/* Сбрасывает сохранённые сведения об аварии после выхода в состояние OFF. */
void psu_pwm_clear_fault_diagnostics(void);

/* Возвращает причину последней аварии по току. */
psu_fault_reason_t psu_pwm_get_fault_reason(void);

/* Возвращает быстрый ток, при котором была зафиксирована авария, мА. */
float psu_pwm_get_fault_current_ma(void);

/* Возвращает текущую опережающую добавку LOADFF к CCR. */
float psu_pwm_get_load_ff_ccr(void);

/* Возвращает 1, если подтверждена дополнительная нагрузка и активен LOADFF. */
uint8_t psu_pwm_get_load_active(void);

/* Возвращает накопленную интегральную часть PI-регулятора в единицах CCR. */
float psu_pwm_get_pid_i_part(void);

#ifdef __cplusplus
}
#endif

#endif /* PSU_PWM_H */
