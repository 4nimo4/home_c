/*
 * Профили PID и опережающей компенсации нагрузки LOADFF.
 *
 * Каждый профиль задаёт параметры PI-регулятора, допустимый диапазон
 * отклонения CCR от REFCCR, скорость изменения CCR и условия работы LOADFF.
 * REFCCR — фактическое значение CCR в момент захвата базы PID.
 *
 * LOADFF не заменяет PI-регулятор: он только быстро добавляет CCR после
 * подтверждённого роста быстрого тока IFAST. Точную коррекцию VPID до PREF
 * выполняет PI в psu_pwm.c.
 */

#include "psu_load_compensation.h"
#include <math.h>


/* Профиль уставки 1...2 В.

   В нижнем диапазоне транзисторный силовой каскад работает в менее линейной
   области и чувствителен к малым изменениям CCR. Поэтому PI-регулятор имеет
   малые коэффициенты, а опережающая компенсация LOADFF полностью запрещена.

   Даже если IFAST изменится на несколько миллиампер из-за шума шунта,
   этот профиль не сможет сдвинуть CCR через ветвь LOADFF. */
static const psu_load_profile_t s_profile_1_to_2 =
{
    /* Рабочий диапазон захваченного быстрого напряжения PREF, В. */
    .pref_min_v = 1.0f,
    .pref_max_v = 2.0f,

    /* Мягкие коэффициенты PI-регулятора для нижнего диапазона. */
    .pid_kp = PSU_PID_KP_1_TO_2,
    .pid_ki = PSU_PID_KI_1_TO_2,

    /* Максимальное допустимое отклонение полного CCR от REFCCR.
       Малый диапазон не позволяет регулятору далеко уйти от базы. */
    .dccr_load_max = 10.0f,
    .dccr_unload_max = 10.0f,

    /* Параметры тока сохраняются в структуре для единообразия профилей.
       Фактически LOADFF отключён нулевыми коэффициентами ниже. */
    .load_i_step_ma = 5.0f,
    .current_return_band_ma = 3.0f,

    /* Нулевой коэффициент и нулевой максимум полностью запрещают LOADFF. */
    .load_ff_ccr_per_ma = 0.0f,
    .load_ff_max_ccr = 0.0f,

    /* Максимальные шаги изменения CCR за один такт PID. */
    .load_slew_step = 3.0f,
    .unload_slew_step = 0.15f,
    .fast_unload_slew_step = 1.0f,
    .slew_near_step = 2.0f,
    .slew_mid_step = 3.0f,

    /* Процентное ограничение не требуется: LOADFF выключен. */
    .load_ff_max_ccr_pct = 0.0f,

    /* Пороги автомата PID и мёртвая зона PI, В. */
    .pid_hold_enter_v = PSU_PID_HOLD_ENTER_1_TO_2,
    .pid_hold_exit_v = PSU_PID_HOLD_EXIT_1_TO_2,
    .pid_deadband_v = PSU_PID_DEADBAND_1_TO_2,

    /* Сдвиг IIR-фильтра быстрого напряжения VPID.
       Значение 2 соответствует коэффициенту обновления 1/4. */
    .vpid_iir_shift = 2u,

    /* Предел накопленной интегральной части PID, отсчёты CCR. */
    .integ_band_ccr = PSU_PID_INTEG_BAND_1_TO_2
};


/* Профиль уставки 2...4 В.

   В этой области PI уже может корректировать заметную просадку напряжения.
   Однако LOADFF по-прежнему выключен: реакция на токовый канал здесь может
   оказаться менее надёжной, чем плавная работа PI после совместного
   подтверждения просадки напряжения и роста тока в psu_pwm.c. */
static const psu_load_profile_t s_profile_2_to_4 =
{
    /* Рабочий диапазон PREF, В. */
    .pref_min_v = 2.0f,
    .pref_max_v = 4.0f,

    /* Коэффициенты PI для диапазона 2...4 В. */
    .pid_kp = PSU_PID_KP_2_TO_4,
    .pid_ki = PSU_PID_KI_2_TO_4,

    /* Допустимый коридор полного CCR относительно REFCCR. */
    .dccr_load_max = 350.0f,
    .dccr_unload_max = 250.0f,

    /* Порог роста тока и полоса возврата к IREF, мА.
       Они пока не создают LOADFF, поскольку коэффициент ниже равен нулю. */
    .load_i_step_ma = 8.0f,
    .current_return_band_ma = 4.0f,

    /* LOADFF намеренно отключён в этом диапазоне. */
    .load_ff_ccr_per_ma = 0.0f,
    .load_ff_max_ccr = 0.0f,

    /* Ограничения скорости изменения CCR за один PID-шаг. */
    .load_slew_step = 15.0f,
    .unload_slew_step = 0.07f,
    .fast_unload_slew_step = 1.0f,
    .slew_near_step = 35.0f,
    .slew_mid_step = 75.0f,

    .load_ff_max_ccr_pct = 0.0f,

    /* Пороги удержания и мёртвая зона PI, В. */
    .pid_hold_enter_v = PSU_PID_HOLD_ENTER_2_TO_4,
    .pid_hold_exit_v = PSU_PID_HOLD_EXIT_2_TO_4,
    .pid_deadband_v = PSU_PID_DEADBAND_2_TO_4,

    /* IIR VPID с коэффициентом 1/4. */
    .vpid_iir_shift = 2u,

    /* Предел интегратора PID, отсчёты CCR. */
    .integ_band_ccr = PSU_PID_INTEG_BAND_2_TO_4
};


/* Профиль уставки 4...8 В.

   Здесь включается умеренная опережающая добавка LOADFF. После подтверждения
   дополнительной нагрузки по току и просадке напряжения она быстро поднимает
   CCR. PI-регулятор затем корректирует оставшуюся ошибку относительно PREF.

   Сам по себе этот профиль не должен запускать LOADFF от одиночного шумового
   кадра: подтверждение события обязан выполнять автомат psu_pwm.c. */
static const psu_load_profile_t s_profile_4_to_8 =
{
    /* Рабочий диапазон PREF, В. */
    .pref_min_v = 4.0f,
    .pref_max_v = 8.0f,

    /* Коэффициенты PI для среднего диапазона. */
    .pid_kp = PSU_PID_KP_4_TO_8,
    .pid_ki = PSU_PID_KI_4_TO_8,

    /* Максимальные отклонения итогового CCR от REFCCR. */
    .dccr_load_max = 800.0f,
    .dccr_unload_max = 600.0f,

    /* Прирост IFAST выше 15 мА является признаком возможной нагрузки.
       Ток считается вернувшимся к базе в полосе ±15 мА около IREF. */
    .load_i_step_ma = 15.0f,
    .current_return_band_ma = 15.0f,

    /* На каждый мА сверх порога LOADFF добавляет 7,5 отсчёта CCR.
       Максимальная добавка ограничена 380 отсчётами. */
    .load_ff_ccr_per_ma = 7.5f,
    .load_ff_max_ccr = 380.0f,

    /* Ограничения скорости движения CCR. */
    .load_slew_step = 20.0f,
    .unload_slew_step = 0.15f,
    .fast_unload_slew_step = 1.0f,
    .slew_near_step = 220.0f,
    .slew_mid_step = 220.0f,

    /* В этом профиле действует только абсолютный предел LOADFF. */
    .load_ff_max_ccr_pct = 0.0f,

    /* Пороги автомата PID и мёртвая зона PI, В. */
    .pid_hold_enter_v = PSU_PID_HOLD_ENTER_4_TO_8,
    .pid_hold_exit_v = PSU_PID_HOLD_EXIT_4_TO_8,
    .pid_deadband_v = PSU_PID_DEADBAND_4_TO_8,

    /* IIR VPID с коэффициентом 1/4. */
    .vpid_iir_shift = 2u,

    /* Максимальная интегральная PI-поправка, CCR. */
    .integ_band_ccr = PSU_PID_INTEG_BAND_4_TO_8
};


/* Профиль уставки 8...12 В.

   Верхний диапазон наиболее чувствителен к изменению CCR и к шумам проводов.
   Поэтому здесь используются отдельные коэффициенты PI, пороги и скорости.

   LOADFF ограничен двумя способами:
   - абсолютным максимумом 350 отсчётов CCR;
   - максимумом 7 %% от базового CCR, переданного в input->ccr_ff.

   При расчёте относительно REFCCR такое ограничение оставляет PI-регулятору
   запас для точного возврата VPID к PREF после первичной компенсации. */
static const psu_load_profile_t s_profile_8_to_12 =
{
    /* Диапазон PREF. Запас 0,01 В исключает выпадение уставки 12,00 В
       из профиля при особенностях округления чисел float. */
    .pref_min_v = 8.0f,
    .pref_max_v = 12.01f,

    /* Коэффициенты PI верхнего диапазона. */
    .pid_kp = PSU_PID_KP_8_TO_12,
    .pid_ki = PSU_PID_KI_8_TO_12,

    /* Общий допустимый коридор итогового CCR относительно REFCCR.
       Он ограничивает сумму LOADFF и PI-поправки. */
    .dccr_load_max = 900.0f,
    .dccr_unload_max = 700.0f,

    /* Порог выбран выше типичного шума IFAST.
       Пока прирост тока меньше 15 мА, LOADFF должен оставаться нулевым. */
    .load_i_step_ma = 15.0f,
    .current_return_band_ma = 15.0f,

    /* Опережающая добавка: 4,5 отсчёта CCR на 1 мА сверх порога. */
    .load_ff_ccr_per_ma = 4.5f,

    /* Абсолютный потолок LOADFF, CCR. */
    .load_ff_max_ccr = 350.0f,

    /* Относительный потолок LOADFF: не более 7 %% от базового CCR. */
    .load_ff_max_ccr_pct = 0.07f,

    /* Ограничения скорости изменения CCR.
       fast_unload_slew_step применяется при подтверждённом RETURN. */
    .load_slew_step = 30.0f,
    .unload_slew_step = 12.0f,
    .fast_unload_slew_step = 80.0f,
    .slew_near_step = 40.0f,
    .slew_mid_step = 100.0f,

    /* Пороги удержания и PI-мёртвая зона, В. */
    .pid_hold_enter_v = PSU_PID_HOLD_ENTER_8_TO_12,
    .pid_hold_exit_v = PSU_PID_HOLD_EXIT_8_TO_12,
    .pid_deadband_v = PSU_PID_DEADBAND_8_TO_12,

    /* Более сильное сглаживание VPID: коэффициент IIR равен 1/8. */
    .vpid_iir_shift = 3u,

    /* Максимальный модуль интегральной части PI, CCR.
       Это не предел полного регистра CCR TIM1. */
    .integ_band_ccr = 250.0f
};

/* Внутреннее состояние LOADFF. s_state сейчас полезно для отладки и будущего
   режима HOLD; наружу в текущей версии выдаётся флаг load_active. */
static psu_load_comp_state_t s_state = PSU_LOAD_COMP_IDLE;
static float s_load_ff_ccr = 0.0f;
static psu_load_range_t s_active_range = PSU_LOAD_RANGE_FF_ONLY;

/* Назначение:
   Выбирает укрупнённый диапазон профиля по текущей уставке.

   Для границ 4 В и 8 В применяется гистерезис: порог перехода вверх
   отличается от порога возврата вниз. Это не позволяет профилю постоянно
   переключаться, когда энкодер или измерение находятся около границы.

   Вход:
   set_v — уставка напряжения, В.

   Возвращает:
   Текущий диапазон из перечисления psu_load_range_t. */
psu_load_range_t psu_load_compensation_get_range(float set_v)
{
    /* Ниже 1 В PID запрещён. Немедленно выбираем режим ручной таблицы CCRFF. */
    if (set_v < PSU_PID_MIN_V)
    {
        s_active_range = PSU_LOAD_RANGE_FF_ONLY;
        return s_active_range;
    }

    /* Предыдущее значение диапазона определяет направление перехода,
       поэтому на границах действует гистерезис. */
    switch (s_active_range)
    {
        case PSU_LOAD_RANGE_1_TO_4V:
            /* Из диапазона 1...4 В переходим выше только от 4,00 В. */
            if (set_v >= PSU_PROFILE_2_4_TO_4_8_UP_V)
            {
                s_active_range = PSU_LOAD_RANGE_4_TO_8V;
            }
            break;

        case PSU_LOAD_RANGE_4_TO_8V:
            /* При росте уставки переход в диапазон 8...12 В происходит
               только начиная с 8,00 В. */
            if (set_v >= PSU_PROFILE_4_8_TO_8_12_UP_V)
            {
                s_active_range = PSU_LOAD_RANGE_8_TO_12V;
            }
            /* При уменьшении уставки возврат в диапазон 1...4 В происходит
               ниже 3,80 В, а не на самой границе 4,00 В. */
            else if (set_v < PSU_PROFILE_4_8_TO_2_4_DOWN_V)
            {
                s_active_range = PSU_LOAD_RANGE_1_TO_4V;
            }
            break;

        case PSU_LOAD_RANGE_8_TO_12V:
            /* Возврат из верхнего диапазона происходит ниже 7,80 В. */
            if (set_v < PSU_PROFILE_8_12_TO_4_8_DOWN_V)
            {
                s_active_range = PSU_LOAD_RANGE_4_TO_8V;
            }
            break;

        case PSU_LOAD_RANGE_FF_ONLY:
        default:
            /* Первый выбор после включения, сброса либо выхода из зоны,
               в которой PID был запрещён. */
            if (set_v < PSU_PROFILE_2_4_TO_4_8_UP_V)
            {
                s_active_range = PSU_LOAD_RANGE_1_TO_4V;
            }
            else if (set_v < PSU_PROFILE_4_8_TO_8_12_UP_V)
            {
                s_active_range = PSU_LOAD_RANGE_4_TO_8V;
            }
            else
            {
                s_active_range = PSU_LOAD_RANGE_8_TO_12V;
            }
            break;
    }

    return s_active_range;
}


/* Назначение:
   Проверяет, разрешена ли работа PID для текущей уставки.

   Вход:
   target_v — уставка напряжения, В.

   Возвращает:
   1, если уставка лежит в диапазоне 1,00...12,00 В;
   0, если PID должен быть отключён и должна работать только таблица CCRFF. */
unsigned char psu_load_compensation_pid_allowed(float target_v)
{
    return ((target_v >= PSU_PID_MIN_V) &&
            (target_v <= PSU_PID_MAX_V)) ? 1u : 0u;
}


/* Назначение:
   Возвращает указатель на набор параметров PID и LOADFF для уставки.

   Вызов psu_load_compensation_get_range() обязателен: он одновременно
   обновляет диапазон с учётом гистерезиса.

   Вход:
   set_v — уставка напряжения, В.

   Возвращает:
   Указатель на постоянную структуру psu_load_profile_t. */
const psu_load_profile_t *psu_load_compensation_get_profile(float set_v)
{
    switch (psu_load_compensation_get_range(set_v))
    {
        case PSU_LOAD_RANGE_1_TO_4V:
            /* В укрупнённом диапазоне 1...4 В выбираем один из двух
               отдельных профилей PI: 1...2 В или 2...4 В. */
            return (set_v < PSU_PROFILE_1_2_TO_2_4_UP_V) ?
                   &s_profile_1_to_2 : &s_profile_2_to_4;

        case PSU_LOAD_RANGE_4_TO_8V:
            return &s_profile_4_to_8;

        case PSU_LOAD_RANGE_8_TO_12V:
            return &s_profile_8_to_12;

        case PSU_LOAD_RANGE_FF_ONLY:
        default:
            /* Безопасный профиль на случай запрещённого PID. Сам PID при этом
               не должен запускаться, поэтому параметры фактически не работают. */
            return &s_profile_1_to_2;
    }
}


/* Назначение:
   Сбрасывает состояние опережающей компенсации LOADFF.

   Вызывается при смене уставки, выключении источника, аварии, новом захвате
   базы PID и переходе в FREEZE. Это исключает перенос старой добавки CCR
   в новую рабочую точку.

   Входных параметров и возвращаемого значения нет. */
void psu_load_compensation_reset(void)
{
    /* Нагрузка больше не считается активной для LOADFF. */
    s_state = PSU_LOAD_COMP_IDLE;

    /* Удаляем сохранённую опережающую добавку. */
    s_load_ff_ccr = 0.0f;
}


/* Назначение:
   Рассчитывает опережающую добавку CCR по подтверждённому росту IFAST.

   LOADFF учитывает только часть прироста тока выше load_i_step_ma. Поэтому
   при пересечении порога не возникает искусственного скачка CCR. Добавка
   ограничивается абсолютным максимумом и, если задано в профиле, долей
   от базового CCR.

   Вход:
   input   — измерения текущего PID-кадра и значения базы;
   profile — параметры активного диапазона.

   Возвращает:
   Структуру с добавкой LOADFF, флагом её активности и запросом возврата.
   В данной реализации request_pid_unwind остаётся равным нулю. */
psu_load_comp_result_t psu_load_compensation_update(
    const psu_load_comp_input_t *input,
    const psu_load_profile_t *profile)
{
    /* Безопасный результат: компенсации нет, нагрузка не активна. */
    psu_load_comp_result_t out = { 0.0f, 0u, 0u };
    float delta_i_ma;
    float ff;
    float max_ccr;

    /* Без входных данных, профиля или активного PID добавка не допускается.
       Также очищаем старое значение, чтобы оно не сохранилось после сброса. */
    if ((input == 0) || (profile == 0) || (input->pid_on == 0u))
    {
        psu_load_compensation_reset();
        return out;
    }

    /* Вычисляем, насколько текущий быстрый ток больше тока базы. */
    delta_i_ma = input->current_fast_ma - input->current_ref_ma;

    /* В профилях 1...4 В коэффициент равен нулю: LOADFF полностью запрещён. */
    if (profile->load_ff_ccr_per_ma <= 0.0f)
    {
        s_state = PSU_LOAD_COMP_IDLE;
        s_load_ff_ccr = 0.0f;
        return out;
    }

    /* Прирост ниже порога не должен двигать CCR через токовую ветвь. */
    if (delta_i_ma < profile->load_i_step_ma)
    {
        s_state = PSU_LOAD_COMP_IDLE;
        s_load_ff_ccr = 0.0f;
        return out;
    }

    /* Порог пройден: LOADFF разрешён. */
    s_state = PSU_LOAD_COMP_LOAD;
    ff = (delta_i_ma - profile->load_i_step_ma) *
         profile->load_ff_ccr_per_ma;

    /* Защита от отрицательной добавки из-за неточности float. */
    if (ff < 0.0f)
    {
        ff = 0.0f;
    }

    /* Начальный потолок — абсолютное ограничение данного профиля. */
    max_ccr = profile->load_ff_max_ccr;

    /* Если задан относительный лимит, используем меньший из абсолютного
       лимита и доли базового CCR. */
    if (profile->load_ff_max_ccr_pct > 0.0f)
    {
        const float rel_max = input->ccr_ff * profile->load_ff_max_ccr_pct;

        if (rel_max < max_ccr)
        {
            max_ccr = rel_max;
        }
    }

    /* Не позволяем LOADFF занять больше разрешённого диапазона CCR. */
    if (ff > max_ccr)
    {
        ff = max_ccr;
    }

    s_load_ff_ccr = ff;
    out.load_ff_ccr = ff;
    out.load_active = (ff > 0.0f) ? 1u : 0u;

    return out;
}


/* Назначение:
   Возвращает нижнюю допустимую границу полного CCR относительно REFCCR. */
float psu_load_compensation_ccr_min(float ccr_anchor,
                                    const psu_load_profile_t *profile)
{
    return ccr_anchor - profile->dccr_unload_max;
}


/* Назначение:
   Возвращает верхнюю допустимую границу полного CCR относительно REFCCR. */
float psu_load_compensation_ccr_max(float ccr_anchor,
                                    const psu_load_profile_t *profile)
{
    return ccr_anchor + profile->dccr_load_max;
}


/* Назначение:
   Ограничивает целевой CCR коридором, заданным вокруг REFCCR. */
float psu_load_compensation_clamp_ccr(float ccr,
                                      float ccr_anchor,
                                      const psu_load_profile_t *profile)
{
    const float lo = psu_load_compensation_ccr_min(ccr_anchor, profile);
    const float hi = psu_load_compensation_ccr_max(ccr_anchor, profile);

    if (ccr < lo)
    {
        return lo;
    }

    if (ccr > hi)
    {
        return hi;
    }

    return ccr;
}


/* Назначение:
   Ограничивает только накопленную интегральную часть PI-регулятора.

   Интегратор является относительной добавкой CCR, поэтому ccr_anchor в
   текущей версии не используется. */
void psu_load_compensation_clamp_integrator(float *i_part,
                                            float ccr_anchor,
                                            const psu_load_profile_t *profile)
{
    float band;

    (void)ccr_anchor;

    if ((i_part == 0) || (profile == 0))
    {
        return;
    }

    band = profile->integ_band_ccr;

    if (band <= 0.0f)
    {
        return;
    }

    if (*i_part > band)
    {
        *i_part = band;
    }
    else if (*i_part < -band)
    {
        *i_part = -band;
    }
}


/* Назначение:
   Выбирает максимальный допустимый шаг изменения CCR за один PID-такт. */
float psu_load_compensation_get_slew_step(float err_ref,
                                          float ccr_target,
                                          float ccr_now,
                                          unsigned char special_unwind,
                                          unsigned char load_active,
                                          const psu_load_profile_t *profile)
{
    const float abs_err = fabsf(err_ref);

    if ((special_unwind != 0u) && (ccr_target < ccr_now))
    {
        return profile->fast_unload_slew_step;
    }

    if ((load_active != 0u) && (ccr_target > ccr_now))
    {
        return profile->load_slew_step;
    }

    if (ccr_target > ccr_now)
    {
        if (abs_err < PSU_SLEW_NEAR_ERR_V)
        {
            return profile->slew_near_step;
        }

        if (abs_err < PSU_SLEW_MID_ERR_V)
        {
            return profile->slew_mid_step;
        }

        return profile->load_slew_step;
    }

    if (ccr_target < ccr_now)
    {
        if (abs_err < PSU_SLEW_NEAR_ERR_V)
        {
            return profile->slew_near_step;
        }

        if (abs_err < PSU_SLEW_MID_ERR_V)
        {
            return profile->slew_mid_step;
        }

        return profile->unload_slew_step;
    }

    return PSU_SLEW_FALLBACK_STEP;
}


/* Назначение:
   Возвращает короткое имя активного диапазона для TFT и UART-лога. */
const char *psu_load_compensation_get_range_text(float set_v)
{
    /* Функция get_range() также обновляет внутреннее состояние гистерезиса. */
    switch (psu_load_compensation_get_range(set_v))
    {
        case PSU_LOAD_RANGE_FF_ONLY:
            return "FF_ONLY";

        case PSU_LOAD_RANGE_1_TO_4V:
            return "1_4V";

        case PSU_LOAD_RANGE_4_TO_8V:
            return "4_8V";

        case PSU_LOAD_RANGE_8_TO_12V:
            return "8_12V";

        default:
            /* Защита на случай некорректного значения перечисления. */
            return "UNKNOWN";
    }
}
