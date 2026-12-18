/* ======================= psu_adc.c ======================= */
/*
 ******************************************************************************
 * Файл: psu_adc.c
 *
 * Назначение:
 * Принимает непрерывные кадры ADC1 через DMA, строит независимые быстрые и
 * интерфейсные ветви фильтрации, калибрует данные по VREFINT и публикует
 * согласованный снимок измерений для главного цикла.
 *
 * Один DMA-кадр содержит три кода: RAW3 напряжения, RAW1 тока шунта и VREFINT.
 * После завершения кадра формируются четыре независимые величины:
 *   - vout_fast_V: RAW3 без UI-фильтра, вход PID и источник PREF;
 *   - vout_filt_V: median-3 RAW3, затем EMA, для TFT/UART;
 *   - current_fast_mA: median-3 RAW1, для защиты и детектора нагрузки;
 *   - current_filt_mA: отдельный фильтр psu_cal.c, для TFT/UART.
 *
 * Такое разделение не позволяет задержке UI-фильтров и косметическим
 * поправкам исказить реакцию PWM/PID либо работу токовой защиты.
 ******************************************************************************
 */

#include "psu_adc.h"
#include "psu_cal.h"
#include "adc.h"


/* Назначение:
   Сохраняет текущее состояние разрешения прерываний и временно запрещает их.

   Короткая критическая секция нужна для безопасного чтения или очистки
   структуры ADC-снимка, которую одновременно может обновлять DMA callback.

   Входных параметров нет.

   Возвращает:
   Предыдущее значение регистра PRIMASK. */
static uint32_t psu_irq_save(void)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();

    return primask;
}


/* Назначение:
   Восстанавливает состояние прерываний, сохранённое psu_irq_save().

   Если прерывания были разрешены до входа в критическую секцию, они снова
   включаются. Если были запрещены внешним кодом, остаются запрещёнными.

   Вход:
   primask — сохранённое значение PRIMASK.

   Возвращаемого значения нет. */
static void psu_irq_restore(uint32_t primask)
{
    if (primask == 0u)
    {
        __enable_irq();
    }
}


/* Дескриптор ADC1, созданный CubeMX. Он нужен для запуска DMA и проверки,
   что callback пришёл именно от используемого в источнике ADC1. */
extern ADC_HandleTypeDef hadc1;

/* DMA-буфер одного полного ADC-кадра.
   Порядок обязан совпадать с настройкой рангов ADC1 в CubeMX:
   [0] — ADC_CHANNEL_3, выходное напряжение RAW3;
   [1] — ADC_CHANNEL_1, токовый канал RAW1;
   [2] — ADC_CHANNEL_VREFINT, внутренняя опора VREFINT.
   volatile нужен, поскольку содержимое записывает DMA. */
volatile uint16_t adc_dma_buf[3] = {0u, 0u, 0u};

/* Совместимые глобальные значения для прикладных модулей и лога.
   В штатной логике они должны обновляться из единого adc_snapshot_t в
   app_update(), чтобы все связанные величины относились к одному кадру. */
float g_vout = 0.0f;
float g_vout_display = 0.0f;
float g_curr_disp = 0.0f;
float g_current_log_ma = 0.0f;
float g_current_fast_ma = 0.0f;
uint16_t g_vout_raw3 = 0u;
uint16_t g_curr_raw1 = 0u;
uint16_t g_vref_raw2 = 0u;

/* Последний опубликованный полностью обработанный ADC-кадр.
   volatile запрещает компилятору кешировать поля, так как запись выполняется
   из callback завершения DMA. */
static volatile adc_snapshot_t s_snapshot;

/* Состояние интерфейсной ветви напряжения:
   история median-3 и экспоненциальный EMA-фильтр. Эта ветвь не используется
   PID, PWM, DCCR, LOADFF и защитой. */
static float s_raw3_ema = 0.0f;
static uint8_t s_raw3_ema_valid = 0u;
static uint16_t s_raw3_hist[3] = {0u, 0u, 0u};
static uint8_t s_raw3_hist_count = 0u;
static uint8_t s_raw3_hist_pos = 0u;

/* Состояние быстрого токового тракта.
   Медиана трёх значений убирает одиночный выброс, но почти не замедляет
   обнаружение перегрузки и изменения нагрузки. */
static uint16_t s_raw1_fast_hist[3] = {0u, 0u, 0u};
static uint8_t s_raw1_fast_hist_count = 0u;
static uint8_t s_raw1_fast_hist_pos = 0u;


/* Назначение:
   Возвращает медиану трёх беззнаковых 16-битных чисел.

   Медианный фильтр удаляет один единичный выброс, не размывая фронт сигнала
   так сильно, как обычное среднее. Это важно при шумном монтаже проводами.

   Вход:
   a, b, c — три кода ADC.

   Возвращает:
   Среднее по порядку значение из a, b и c. */
static uint16_t median3_u16(uint16_t a, uint16_t b, uint16_t c)
{
    /* Три сравнения и перестановки сортируют только настолько, насколько
       необходимо для определения среднего элемента. */
    if (a > b)
    {
        uint16_t t = a;
        a = b;
        b = t;
    }

    if (b > c)
    {
        uint16_t t = b;
        b = c;
        c = t;
    }

    if (a > b)
    {
        uint16_t t = a;
        a = b;
        b = t;
    }

    return b;
}


/* Назначение:
   Возвращает ступенчатую косметическую поправку напряжения VOUT для TFT/UART.

   Поправка применяется только после основного измерительного тракта, чтобы
   приблизить показание интерфейса к контрольному мультиметру. Она не должна
   изменять g_vout, PID, PWM, PREF, FF-таблицу и защиту.

   Вход:
   vout_raw_V — напряжение после основной калибровки и UI-фильтра, В.

   Возвращает:
   Добавку к отображаемому напряжению, В. */
float psu_adc_get_vout_display_correction(float vout_raw_V)
{
    if (vout_raw_V >= 8.0f)
    {
        return 0.125f;
    }

    if (vout_raw_V >= 6.0f)
    {
        return 0.135f;
    }

    if (vout_raw_V >= 4.0f)
    {
        return 0.145f;
    }

    return 0.155f;
}


/* Назначение:
   Возвращает ступенчатую косметическую поправку UI-тока.

   Входной и возвращаемый ток этой функции измеряются в амперах. Функция не
   используется быстрым каналом IFAST: защита, ILIM и аварийное отключение
   работают с независимым током без этой поправки.

   Вход:
   iout_raw_I — ток после основной калибровки, А.

   Возвращает:
   Добавку к току для TFT/UART, А. */
float psu_adc_get_iout_display_correction(float iout_raw_I)
{
    if (iout_raw_I >= 0.095f)
    {
        return -0.0010f;
    }

    if (iout_raw_I >= 0.075f)
    {
        return -0.0003f;
    }

    if (iout_raw_I >= 0.055f)
    {
        return 0.0003f;
    }

    if (iout_raw_I >= 0.035f)
    {
        return 0.0008f;
    }

    return 0.0015f;
}


/* Назначение:
   Сбрасывает фильтры ADC и все связанные опубликованные значения.

   Вызывается при старте, включении, выключении и сбросе аварии. Благодаря
   очистке история предыдущего режима не влияет на измерения нового режима.
   На время сброса запрещаются прерывания, чтобы callback DMA не изменил часть
   данных посреди операции.

   Входных параметров и возвращаемого значения нет. */
void psu_adc_reset_filters(void)
{
    uint32_t primask = psu_irq_save();

    /* Очищаем median-3 и EMA интерфейсного напряжения. */
    s_raw3_ema = 0.0f;
    s_raw3_ema_valid = 0u;
    s_raw3_hist[0] = 0u;
    s_raw3_hist[1] = 0u;
    s_raw3_hist[2] = 0u;
    s_raw3_hist_count = 0u;
    s_raw3_hist_pos = 0u;

    /* Очищаем историю median-3 быстрого тока. */
    s_raw1_fast_hist[0] = 0u;
    s_raw1_fast_hist[1] = 0u;
    s_raw1_fast_hist[2] = 0u;
    s_raw1_fast_hist_count = 0u;
    s_raw1_fast_hist_pos = 0u;

    /* Удаляем опубликованный кадр: до первого нового DMA callback его нет. */
    s_snapshot.seq = 0u;
    s_snapshot.raw_vout3 = 0u;
    s_snapshot.raw_curr1 = 0u;
    s_snapshot.raw_vref2 = 0u;
    s_snapshot.vout_fast_V = 0.0f;
    s_snapshot.vout_filt_V = 0.0f;
    s_snapshot.current_fast_mA = 0.0f;
    s_snapshot.current_filt_mA = 0.0f;

    /* Обнуляем совместимые глобальные значения. */
    g_vout = 0.0f;
    g_vout_display = 0.0f;
    g_curr_disp = 0.0f;
    g_current_log_ma = 0.0f;
    g_current_fast_ma = 0.0f;
    g_vout_raw3 = 0u;
    g_curr_raw1 = 0u;
    g_vref_raw2 = 0u;

    /* Очищаем независимый UI-фильтр RAW1, находящийся в psu_cal.c. */
    psu_filter_raw1_reset();

    psu_irq_restore(primask);
}


/* Назначение:
   Очищает измерительный тракт и запускает ADC1 с DMA на три ранга.

   Без успешного запуска ADC невозможно безопасно регулировать силовую часть,
   поэтому ошибка HAL передаётся в Error_Handler().

   Входных параметров и возвращаемого значения нет. */
void psu_adc_init(void)
{
    psu_adc_reset_filters();

    /* DMA в непрерывном режиме записывает один кадр из трёх uint16_t значений. */
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, 3u) != HAL_OK)
    {
        Error_Handler();
    }
}


/* Назначение:
   Callback HAL по завершении одного полного ADC DMA-кадра ADC1.

   Функция читает три ранга DMA, строит независимые фильтры VOUT и IFAST,
   выполняет ратиометрическую калибровку относительно VREFINT и публикует
   согласованную структуру adc_snapshot_t.

   Вход:
   hadc — дескриптор ADC, завершившего преобразование.

   Возвращаемого значения нет. */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    /* Локальный кадр. Он полностью формируется до записи в s_snapshot. */
    adc_snapshot_t next;

    uint16_t raw_vout;
    uint16_t raw_curr;
    uint16_t raw_vref;
    uint16_t raw_vout_med;
    uint16_t raw_curr_med;

    /* Если в проекте появится другой ADC, его callback здесь не обрабатываем. */
    if (hadc != &hadc1)
    {
        return;
    }

    /* Забираем один завершённый кадр из DMA-буфера согласно рангам ADC. */
    raw_vout = adc_dma_buf[0];
    raw_curr = adc_dma_buf[1];
    raw_vref = adc_dma_buf[2];

    /* Калибровочные формулы делят на VREFINT. Подставляем безопасный код при
       невалидном нуле, чтобы единственный плохой кадр не вызвал деление на 0. */
    if (raw_vref == 0u)
    {
        raw_vref = CAL_VREFINT_NOM_COUNTS;
    }

    /* UI-ветвь VOUT: записываем RAW3 в кольцо истории median-3. */
    s_raw3_hist[s_raw3_hist_pos] = raw_vout;
    s_raw3_hist_pos = (uint8_t)((s_raw3_hist_pos + 1u) % 3u);

    if (s_raw3_hist_count < 3u)
    {
        ++s_raw3_hist_count;
    }

    /* До заполнения трёх ячеек нельзя получить медиану, поэтому временно
       используется текущий RAW3. */
    raw_vout_med = (s_raw3_hist_count < 3u) ? raw_vout :
        median3_u16(s_raw3_hist[0], s_raw3_hist[1], s_raw3_hist[2]);

    /* Первый отсчёт сразу инициализирует EMA без искусственного разгона от 0. */
    if (s_raw3_ema_valid == 0u)
    {
        s_raw3_ema = (float)raw_vout_med;
        s_raw3_ema_valid = 1u;
    }
    else
    {
        /* EMA = EMA + alpha * (новое - EMA). */
        s_raw3_ema += VOUT_UI_FILTER_ALPHA *
                      ((float)raw_vout_med - s_raw3_ema);
    }

    /* Быстрая ветвь тока: аналогично ведём историю только для median-3. */
    s_raw1_fast_hist[s_raw1_fast_hist_pos] = raw_curr;
    s_raw1_fast_hist_pos = (uint8_t)((s_raw1_fast_hist_pos + 1u) % 3u);

    if (s_raw1_fast_hist_count < 3u)
    {
        ++s_raw1_fast_hist_count;
    }

    /* До заполнения трёх значений быстрый ток использует текущий RAW1. */
    raw_curr_med = (s_raw1_fast_hist_count < 3u) ? raw_curr :
        median3_u16(s_raw1_fast_hist[0], s_raw1_fast_hist[1], s_raw1_fast_hist[2]);

    /* Сохраняем исходные коды кадра для диагностики и UART-лога. */
    next.raw_vout3 = raw_vout;
    next.raw_curr1 = raw_curr;
    next.raw_vref2 = raw_vref;

    /* В PID поступает напряжение из текущего RAW3 без UI-медианы и EMA. */
    next.vout_fast_V = psu_cal_vout_linear(raw_vout, raw_vref);

    /* Для TFT/UART EMA-код округляется до целого и затем калибруется. */
    next.vout_filt_V =
        psu_cal_vout_linear((uint16_t)(s_raw3_ema + 0.5f), raw_vref);

    /* Защита и детектор нагрузки получают IFAST после median-3. */
    next.current_fast_mA = psu_cal_current_fast_mA(raw_curr_med, raw_vref);

    /* TFT/UART получают ток из отдельного оконного фильтра RAW1. */
    next.current_filt_mA = psu_cal_current_mA(raw_curr, raw_vref);

    /* Последовательный номер назначается последним перед публикацией.
       Готовый локальный кадр присваивается целиком, чтобы читатель получил
       взаимосвязанные поля одного завершённого преобразования. */
    next.seq = s_snapshot.seq + 1u;
    s_snapshot = next;
}


/* Назначение:
   Безопасно копирует последний опубликованный ADC-снимок.

   Прерывания кратко запрещаются, поэтому DMA callback не может изменить поля
   структуры посреди копирования. Это предотвращает смешивание двух кадров.

   Вход:
   out — указатель на структуру adc_snapshot_t для результата.

   Возвращает:
   1 — получен хотя бы один кадр ADC;
   0 — out равен NULL или после сброса ещё не было ADC-кадра. */
uint8_t psu_adc_get_snapshot(adc_snapshot_t *out)
{
    uint32_t primask;

    if (out == 0)
    {
        return 0u;
    }

    primask = psu_irq_save();
    *out = s_snapshot;
    psu_irq_restore(primask);

    return (out->seq != 0u) ? 1u : 0u;
}


/* Назначение:
   Возвращает UI-напряжение и UI-ток через старый совместимый интерфейс.

   Новые модули должны использовать psu_adc_get_snapshot(), поскольку он даёт
   также быстрые величины и гарантирует согласованность одного ADC-кадра.

   Вход:
   vout_V     — указатель для VOUT, В; может быть NULL;
   current_mA — указатель для UI-тока, мА; может быть NULL.

   Возвращаемого значения нет. */
void psu_adc_read_all(float *vout_V, float *current_mA)
{
    adc_snapshot_t snap;

    /* Пока кадра нет, возвращаем безопасные нули вместо неинициализированных
       измерений. */
    if (psu_adc_get_snapshot(&snap) == 0u)
    {
        if (vout_V != 0)
        {
            *vout_V = 0.0f;
        }

        if (current_mA != 0)
        {
            *current_mA = 0.0f;
        }

        return;
    }

    if (vout_V != 0)
    {
        *vout_V = snap.vout_filt_V;
    }

    if (current_mA != 0)
    {
        *current_mA = snap.current_filt_mA;
    }
}
