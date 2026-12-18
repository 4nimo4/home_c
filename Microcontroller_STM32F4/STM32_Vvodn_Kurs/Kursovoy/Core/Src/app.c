/* =========================== app.c =========================== */
/*
 ******************************************************************************
 * Файл: app.c
 *
 * Назначение:
 * Главный координатор логики лабораторного регулируемого источника питания.
 *
 * Модуль объединяет измерения ADC с DMA, энкодер, PWM TIM1, PID/ПИ-логику,
 * защиту по току, TFT, UART-лог и светодиоды. Основная силовая ветвь работает
 * по флагу TIM2 один раз в 1 мс. Экран обновляется короткими шагами раз в
 * 20 мс, а UART-лог передаётся раз в 250 мс или сразу при важном событии.
 *
 * Важно:
 * Быстрые значения g_vout и g_current_fast_ma применяются управляющей
 * логикой, PID и защитой. Значения TFT/UART формируются UI-ветвью фильтров,
 * затем могут получить косметическую поправку, поэтому могут отличаться от
 * быстрых данных, которыми реально управляется силовой ключ.
 ******************************************************************************
 */

#include "PID_regulator.h"
#include "app.h"
#include "psu_adc.h"
#include "psu_pwm.h"
#include "psu_encoder.h"
#include "psu_uart.h"
#include "psu_display.h"
#include "psu_load_compensation.h"
#include "tim.h"

/* Дескрипторы CubeMX.
   TIM1 выдаёт ШИМ на силовой ключ, TIM2 формирует базовый 1-мс тик. */
extern TIM_HandleTypeDef htim1;
extern TIM_HandleTypeDef htim2;

/* Флаг нового миллисекундного тика TIM2.
   Устанавливается из обработчика прерывания, сбрасывается в app_update(). */
volatile uint8_t g_tick_flag = 0u;

/* Монотонный счётчик времени в миллисекундах.
   Используется для планирования задач, антидребезга и мигания LED. */
volatile uint32_t g_ms_counter = 0u;

/* Текущая уставка, задаваемая энкодером, В. Диапазон: 0,00...12,00 В. */
float g_target_voltage = 0.0f;

/* Отфильтрованный UI-ток, мА. Предназначен для экрана и UART, не для защиты. */
float g_current_ma = 0.0f;

/* Признак штатно включённого состояния источника питания. */
uint8_t g_system_active = 0u;

/* Признак активности экрана и регулярного UART-журнала. */
uint8_t g_display_on = 0u;

/* Флаг аварийного отключения по сверхтоку. */
uint8_t g_fault_overcurrent = 0u;

/* Глобальный экземпляр регулятора.
   Начальные коэффициенты нулевые: реальные kP и kI выбирает psu_pwm по
   текущему профилю напряжения до первого вызова regulator_update().
   Поле target формально указывает на уставку энкодера, но рабочая логика PID
   в psu_pwm использует собственный захваченный PREF, а не g_target_voltage. */
regulator_t g_reg = {
    .kP = 0.0f, .kI = 0.0f, .kD = 0.0f,
    .output_min = 0.0f, .output_max = (float)PWM_ARR,
    .target = &g_target_voltage, .feedback = &g_vout,
    .prev_error = 0.0f, .i_part = 0.0f, .output = 0.0f
};

/* Служебные переменные антидребезга кнопки и периодического планировщика. */
static uint32_t btn_press_time = 0u;
static uint8_t btn_last_state = 1u;
static uint32_t last_log_ms = 0u;
static uint8_t last_fault_state = 0u;
static uint8_t fast_spike_latched = 0u;
static uint8_t fast_spike_event = 0u;
static uint32_t last_led_ms = 0u;
static uint32_t last_disp_ms = 0u;

/* Внешние данные psu_pwm, применяемые для подробного диагностического лога. */
extern uint8_t g_pid_active;
extern uint32_t g_ccr_ff_last;

/* Локальные функции обработки кнопки и светодиодов. */
static void app_btn_update(void);
static void app_led_update(void);


/* Назначение:
   Применяет косметическую поправку к UI-току для TFT и UART.

   Вход:
   iout_raw_mA — ток после UI-фильтра и основной ратиометрической калибровки,
                 мА.

   Результат:
   Скорректированный ток в мА, ограниченный снизу нулём.

   Поправка не влияет на IFAST, ограничение увеличения CCR, подтверждение
   перегрузки и аварийную защиту. Все эти силовые механизмы используют быстрый
   отдельный канал тока. */
static float app_iout_display_mA(float iout_raw_mA)
{
    /* Функция ADC возвращает поправку в амперах, поэтому переводим её в мА. */
    float iout_display_mA = iout_raw_mA +
        1000.0f * psu_adc_get_iout_display_correction(iout_raw_mA / 1000.0f);

    /* Отрицательный ток на экране и в логе не показывается. */
    return (iout_display_mA > 0.0f) ? iout_display_mA : 0.0f;
}


/* Назначение:
   Инициализирует прикладные подсистемы лабораторного источника.

   Последовательность включает запуск ADC DMA, PWM, энкодера, UART и TFT.
   После начальной проверки TFT подсветка гасится, поскольку система должна
   стартовать в выключенном состоянии. Затем сбрасывается регулятор и
   запускается TIM2, формирующий миллисекундные тики.

   Входных параметров и возвращаемого значения нет. */
void app_init(void)
{
    /* Инициализация измерений, силового выхода и внешнего интерфейса. */
    psu_adc_init();
    psu_pwm_init();
    psu_encoder_init();
    psu_uart_init();
    psu_display_init();

    /* При старте источник выключен, поэтому отключаем подсветку TFT. */
    HAL_GPIO_WritePin(TFT_LED_GPIO_Port, TFT_LED_Pin, GPIO_PIN_RESET);

    /* Явно задаём безопасное начальное состояние приложения. */
    g_system_active = 0u;
    g_target_voltage = 0.0f;
    g_current_ma = 0.0f;
    g_fault_overcurrent = 0u;
    g_display_on = 0u;

    /* Очищаем интегратор и внутреннее состояние регулятора. */
    regulator_init(&g_reg);

    /* TIM2 работает с прерываниями и создаёт базовый такт приложения 1 мс. */
    HAL_TIM_Base_Start_IT(&htim2);
}


/* Назначение:
   Выполняет один проход неблокирующей прикладной логики.

   Функция вызывается непрерывно из while(1). Силовая часть исполняется только
   когда TIM2 установил g_tick_flag: на ней читается снимок ADC, обновляется
   энкодер и вызывается psu_pwm_update(). Независимо от 1-мс ветви по своим
   временным интервалам обслуживаются кнопка, LED, экран и UART-лог.

   Входных параметров и возвращаемого значения нет. */
void app_update(void)
{
    /* Последовательный номер нового ADC-кадра. Нужен PWM/PID для обработки
       каждого кадра не более одного раза. Ноль означает, что нового кадра
       на текущем тике получить не удалось. */
    uint32_t adc_seq = 0u;

    /* Быстрая прикладная ветвь: один запуск на каждый 1-мс тик TIM2. */
    if (g_tick_flag)
    {
        adc_snapshot_t adc = {0};

        /* Если ADC-кадр временно недоступен, сохраняем предыдущее g_vout как
           безопасное начальное значение UI-напряжения. */
        float vout_ui_filtered_v = g_vout;

        /* Подтверждаем обработку тика до выполнения следующих действий. */
        g_tick_flag = 0u;

        /* Получаем согласованный снимок трёх каналов ADC, опубликованный DMA. */
        if (psu_adc_get_snapshot(&adc))
        {
            adc_seq = adc.seq;

            /* Быстрое VOUT: вход PID, логики LED и управления ШИМ.
               Оно не содержит UI EMA и экранную косметическую поправку. */
            g_vout = adc.vout_fast_V;

            /* UI-ток — только для интерфейса; IFAST остаётся током защиты. */
            g_current_ma = adc.current_filt_mA;
            g_current_fast_ma = adc.current_fast_mA;
            vout_ui_filtered_v = adc.vout_filt_V;

            /* Сохраняем RAW-коды для экрана и расширенного UART-лога. */
            g_vout_raw3 = adc.raw_vout3;
            g_curr_raw1 = adc.raw_curr1;
            g_vref_raw2 = adc.raw_vref2;
        }

        /* Энкодер активен только в рабочем состоянии источника. */
        if (g_system_active)
        {
            psu_encoder_update();
        }

        /* psu_pwm выполняет базовую таблицу CCRFF, PID, компенсацию нагрузки,
           slew-rate, ограничение по току и аварийное отключение. */
        psu_pwm_update(adc_seq);

        /* Читаем реально выставленный CCR после завершения работы psu_pwm. */
        uint16_t ccr_now = (uint16_t)__HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1);

        /* При полностью закрытом ключе не показываем на UI остаточный шум ADC. */
        if (ccr_now == 0u)
        {
            g_vout_display = 0.0f;
            g_curr_disp = 0.0f;
        }
        else
        {
            /* Эти поправки применяются только к данным TFT/UART и не могут
               повлиять на PID, ШИМ, быстрый ток либо аварийную защиту. */
            g_vout_display = vout_ui_filtered_v +
                psu_adc_get_vout_display_correction(vout_ui_filtered_v);
            g_curr_disp = app_iout_display_mA(g_current_ma);
        }

        /* Совместимое имя UI-тока, используемое модулем UART и дисплеем. */
        g_current_log_ma = g_curr_disp;

        /* Фиксируем только фронт всплеска IFAST. Гистерезис не позволяет
           генерировать множество внеочередных логов около одного порога. */
        if (g_current_fast_ma >= LOG_FAST_SPIKE_MA)
        {
            if (!fast_spike_latched)
            {
                fast_spike_latched = 1u;
                fast_spike_event = 1u;
            }
        }
        else if (g_current_fast_ma <= LOG_FAST_SPIKE_RELEASE_MA)
        {
            fast_spike_latched = 0u;
        }
    }

    /* Кнопка и LED обновляются раз в 10 мс. Это достаточно для антидребезга
       и не расходует время основного 1-мс управления. */
    if ((g_ms_counter - last_led_ms) >= LED_INTERVAL_MS)
    {
        last_led_ms = g_ms_counter;
        app_btn_update();
        app_led_update();

        /* PD15 отображает уровень CCR; его обслуживает модуль PWM. */
        psu_pwm_led_sync();
    }

    /* TFT рисует лишь один шаг кадра за вызов, чтобы SPI2 не блокировал цикл. */
    if (g_display_on && ((g_ms_counter - last_disp_ms) >= DISP_STEP_INTERVAL_MS))
    {
        last_disp_ms = g_ms_counter;
        psu_display_update();
    }

    /* Регулярный и событийный UART-лог работает только при включённом UI. */
    if (g_display_on)
    {
        uint8_t oc_warning_event = psu_pwm_take_overcurrent_warning();
        uint8_t fault_event = (uint8_t)(g_fault_overcurrent && !last_fault_state);
        uint8_t fast_event = fast_spike_event;
        uint8_t periodic_log = (uint8_t)((g_ms_counter - last_log_ms) >= LOG_INTERVAL_MS);

        /* События одноразовые: после считывания подтверждаем их обработку. */
        fast_spike_event = 0u;
        last_fault_state = g_fault_overcurrent;

        /* Передаём строку регулярно и сразу при предупреждении, аварии или
           фронте заметного всплеска быстрого тока. */
        if (periodic_log || oc_warning_event || fault_event || fast_event)
        {
            uint16_t ccr_now = (uint16_t)__HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1);
            adc_snapshot_t log_adc = {0};
            const psu_manual_point_t *pt = psu_pwm_get_manual_point(g_target_voltage);

            /* Ручная контрольная точка используется для разницы с измерением. */
            float vm_v = pt->vm_v;
            float im_ma = pt->im_a * 1000.0f;

            last_log_ms = g_ms_counter;

            /* Обычно читается новый согласованный кадр. Если он занят DMA,
               лог всё равно отправляется по последним известным значениям. */
            if (!psu_adc_get_snapshot(&log_adc))
            {
                log_adc.vout_filt_V = g_vout;
                log_adc.current_filt_mA = g_current_ma;
                log_adc.current_fast_mA = g_current_fast_ma;
            }

            /* Повторяем UI-поправки для значений, передаваемых в конкретной
               лог-строке. При закрытом ключе оба значения принудительно ноль. */
            float log_vout_display = (ccr_now == 0u) ? 0.0f :
                (log_adc.vout_filt_V +
                 psu_adc_get_vout_display_correction(log_adc.vout_filt_V));
            float log_iout_display_ma = (ccr_now == 0u) ? 0.0f :
                app_iout_display_mA(log_adc.current_filt_mA);

            /* Получаем диагностические величины PID без изменения его состояния. */
            float pid_ref_v = psu_pwm_get_pid_reference_v();
            float pid_ref_ccr = psu_pwm_get_pid_reference_ccr();
            float pid_input_v = psu_pwm_get_pid_input_v();
            float pid_error_v = psu_pwm_get_pid_error_v();
            int32_t pid_dccr = (int32_t)ccr_now - (int32_t)g_ccr_ff_last;
            float pid_load_ff_ccr = psu_pwm_get_load_ff_ccr();
            float pid_i_part = psu_pwm_get_pid_i_part();

            /* Формируем расширенную строку диагностического журнала. */
            psu_uart_log(g_ms_counter, g_system_active,
                g_target_voltage, log_vout_display,
                log_vout_display - vm_v,
                log_iout_display_ma,
                log_iout_display_ma - im_ma,
                log_adc.current_fast_mA,
                psu_pwm_get_overcurrent_count(), g_fault_overcurrent,
                ccr_now, (uint16_t)g_ccr_ff_last,
                pid_load_ff_ccr, pid_i_part,
                pid_ref_v, pid_input_v, pid_error_v, pid_dccr,
                psu_pwm_get_pid_status(),
                psu_pwm_get_fault_current_ma(),
                log_adc.raw_vref2, pid_ref_ccr);
        }
    }
}


/* Назначение:
   Обрабатывает кнопку PC4: включение, штатное выключение и сброс аварии.

   Действие выполняется по отпусканию кнопки, если она была удержана минимум
   BTN_DEBOUNCE_MS. Переходы состояний:
     авария       -> выключено;
     выключено    -> включено, уставка 0 В;
     включено     -> выключено.

   При каждом переходе сбрасываются фильтры ADC и регулятор. Подсветка TFT и
   флаг g_display_on переключаются синхронно. Входных параметров и результата
   нет. */
static void app_btn_update(void)
{
    /* Кнопка подключена с подтяжкой: 1 — отпущена, 0 — нажата. */
    uint8_t btn_now = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4);

    /* Запоминаем момент фронта нажатия. */
    if (btn_last_state && !btn_now)
    {
        btn_press_time = g_ms_counter;
    }

    /* Реагируем на отпускание после подтверждённой длительности нажатия. */
    if (!btn_last_state && btn_now &&
        ((g_ms_counter - btn_press_time) >= BTN_DEBOUNCE_MS))
    {
        if (g_fault_overcurrent)
        {
            /* Из аварии допускается только переход в выключенное состояние. */
            g_fault_overcurrent = 0u;
            g_system_active = 0u;
            g_target_voltage = 0.0f;
            psu_pwm_clear_fault_diagnostics();
            psu_adc_reset_filters();
            regulator_init(&g_reg);
        }
        else if (!g_system_active)
        {
            /* Включение всегда начинается с нулевой уставки и чистых фильтров. */
            g_target_voltage = 0.0f;
            psu_pwm_clear_fault_diagnostics();
            psu_adc_reset_filters();
            regulator_init(&g_reg);
            g_system_active = 1u;
        }
        else
        {
            /* Штатное выключение: PWM закроется логикой psu_pwm_update(). */
            g_system_active = 0u;
            g_target_voltage = 0.0f;
            psu_adc_reset_filters();
            regulator_init(&g_reg);
        }

        /* При каждом переходе включаем либо гасим экран и UART-интерфейс. */
        g_display_on ^= 1u;
        HAL_GPIO_WritePin(TFT_LED_GPIO_Port, TFT_LED_Pin,
                          g_display_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }

    /* Запоминаем текущее состояние для обнаружения следующего фронта. */
    btn_last_state = btn_now;
}


/* Назначение:
   Обновляет LED платы STM32F4Discovery.

   PD13 — источник штатно включён.
   PD12 — уставка и быстрое напряжение различаются меньше LED_DEADBAND_V.
   PD14 — мигает при аварии по сверхтоку.
   PD15 — обслуживается отдельно в psu_pwm_led_sync() и показывает CCR > 50 %.

   Входных параметров и возвращаемого значения нет. */
static void app_led_update(void)
{
    float err = g_target_voltage - g_vout;

    /* Используем модуль разницы уставки и быстрого измерения. */
    if (err < 0.0f)
    {
        err = -err;
    }

    /* Зелёный PD13: штатное включённое состояние источника. */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13,
                      g_system_active ? GPIO_PIN_SET : GPIO_PIN_RESET);

    /* Оранжевый PD12: быстрое напряжение находится около уставки.
       При уставке 0 В и включённой системе он также может загореться, что
       означает закрытый ключ и малое остаточное напряжение. */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12,
                      (g_system_active && err < LED_DEADBAND_V) ?
                      GPIO_PIN_SET : GPIO_PIN_RESET);

    /* Красный PD14: авария с миганием 250 мс включено / 250 мс выключено. */
    if (g_fault_overcurrent)
    {
        uint8_t blink = (g_ms_counter / 250u) & 1u;
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14,
                          blink ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
    else
    {
        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_14, GPIO_PIN_RESET);
    }
}
