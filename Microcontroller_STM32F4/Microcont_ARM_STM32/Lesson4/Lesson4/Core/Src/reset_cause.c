/*
 * reset_cause.c
 *  Определение причины сброса и запись в Sector 11.
 */

#include "reset_cause.h"
#include "flash_store.h"
#include "rtc.h"
#include <string.h>

static uint16_t s_flags   = 0;   /* маска RC_*                     */
static uint32_t s_csr_raw = 0;   /* сырое значение RCC_CSR         */

/* --- Таблица меток причин сброса (для текста во Flash) --- */
typedef struct { uint16_t mask; const char *tag; } RcName_t;

static const RcName_t RC_NAMES[] = {
    { RC_PIN,  "NR"   },
	{ RC_BOR,  "BOR"  },
	{ RC_POR,  "POR"  },
    { RC_SFT,  "SW"   },
    { RC_IWDG, "WDT"  },
    { RC_WWDG, "WWDT" },
    { RC_LPWR, "LPWR" },
    { RC_OBL,  "OBL"  },
};
#define RC_NAMES_COUNT (sizeof(RC_NAMES) / sizeof(RC_NAMES[0]))

void ResetCause_FillText(uint16_t flags, char *out, uint32_t cap)
{
    uint32_t used = 0;
    if (out == NULL || cap == 0) return;
    out[0] = '\0';

    for (uint32_t i = 0; i < RC_NAMES_COUNT && used < cap - 1; i++)
    {
        if (!(flags & RC_NAMES[i].mask)) continue;
        if (used) out[used++] = '+';
        const char *t = RC_NAMES[i].tag;
        while (*t && used < cap - 1) out[used++] = *t++;
    }
    if (used == 0) {
        const char *t = "UNK";
        while (*t && used < cap - 1) out[used++] = *t++;
    }
    out[used] = '\0';
}

/* ---------------------------------------------------------------------------
 *  Декод битов RCC_CSR в нашу маску.
 *  Используем макрос HAL_IS_BIT_SET и имена битов RCC_CSR_* из HAL —
 *  так не ошибаемся в номерах.
 * -------------------------------------------------------------------------*/
static void decode_csr(uint32_t csr)
{
    s_flags = 0;

    if (HAL_IS_BIT_SET(csr, RCC_CSR_PINRSTF))   s_flags |= RC_PIN;
    if (HAL_IS_BIT_SET(csr, RCC_CSR_PORRSTF))   s_flags |= RC_POR;
	#ifdef RCC_CSR_BORRSTF
    	if (HAL_IS_BIT_SET(csr, RCC_CSR_BORRSTF)) s_flags |= RC_BOR;
	#endif
    if (HAL_IS_BIT_SET(csr, RCC_CSR_SFTRSTF))   s_flags |= RC_SFT;
    if (HAL_IS_BIT_SET(csr, RCC_CSR_IWDGRSTF))  s_flags |= RC_IWDG;
    if (HAL_IS_BIT_SET(csr, RCC_CSR_WWDGRSTF))  s_flags |= RC_WWDG;
    if (HAL_IS_BIT_SET(csr, RCC_CSR_LPWRRSTF))  s_flags |= RC_LPWR;
#ifdef RCC_CSR_OBLRSTF
    if (HAL_IS_BIT_SET(csr, RCC_CSR_OBLRSTF))   s_flags |= RC_OBL;
#endif
}

void ResetCause_Detect(void)
{
    s_csr_raw = RCC->CSR;      /* 1. запомнили «как есть»          */
    decode_csr(s_csr_raw);     /* 2. расшифровали в маску          */
    __HAL_RCC_CLEAR_RESET_FLAGS(); /* 3. чистим ПОСЛЕ чтения        */
}

uint16_t ResetCause_GetFlags(void) { return s_flags; }

void ResetCause_ShowLed(void)
{
    GPIO_PinState red    = GPIO_PIN_RESET;
    GPIO_PinState orange = GPIO_PIN_RESET;

    if (s_flags & RC_PIN)                 red    = GPIO_PIN_SET; /* кнопка Reset */
    if (s_flags & (RC_IWDG | RC_WWDG))    orange = GPIO_PIN_SET; /* watchdog     */

    HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, red);     /* Red    PD14 */
    HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, orange);  /* Orange PD13 */
}

void ResetCause_SaveToFlash(void)
{
    ResetUnion_t u;
    memset(&u, 0, sizeof(u));

    /* 1) Текст причины -> записываем прямо во Flash (ASCII). */
    ResetCause_FillText(s_flags, u.rec.reason, REASON_TEXT_LEN);

    /* 2) Остальные поля. */
    u.rec.magic        = RESET_MAGIC;
    u.rec.csr_snapshot = s_csr_raw;
    u.rec.uptime_ms    = HAL_GetTick();

    /* 3) Время из RTC (BCD). Порядок: СНАЧАЛА время, ПОТОМ дата — так требует HAL. */
    RTC_TimeTypeDef t = {0};
    RTC_DateTypeDef d = {0};
    HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BCD);
    HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BCD);

    u.rec.stamp.hour    = t.Hours;
    u.rec.stamp.minute  = t.Minutes;
    u.rec.stamp.second  = t.Seconds;
    u.rec.stamp.day     = d.Date;
    u.rec.stamp.month   = d.Month;
    u.rec.stamp.weekday = d.WeekDay;
    u.rec.stamp.year    = d.Year;

    /* 4) counter = предыдущий + 1 (первая запись — 1). */
    ResetUnion_t prev;
    uint16_t n = flash_reset_store_read_last(&prev);
    u.rec.counter = (n > 0) ? (prev.rec.counter + 1) : 1;

    flash_reset_store_write(&u);
}

