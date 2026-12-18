/*
 * bkp_log.c
 *
 *  Created on: 19 окт. 2026 г.
 *      Author: mikhail
 *
 * НАЗНАЧЕНИЕ ФАЙЛА:
 *   Простейший кольцевой лог в Backup SRAM (BKPSRAM) — области памяти,
 *   которая сохраняет содержимое при любом сбросе MCU и в режимах
 *   SLEEP/STOP/STANDBY (пока держится VBAT/питание backup-домена).
 *   Используется как энергонезависимое (в рамках сессии питания)
 *   хранилище диагностических данных между входами в STANDBY,
 *   когда обычная RAM теряется полностью.
 */

#include "bkp_log.h"
#include "stm32f4xx_hal.h"
#include "rtc.h"

/*
 * BKPSRAM: 4 КБ RAM, адресуется через BKPSRAM_BASE.
 * На F407 доступ к BKPSRAM — по байтам, но требует включения
 * тактирования и PWR-домена (BKPSRAM включён, если PWR включён).
 *
 * Схема хранения:
 *   [RTC_BKP_DR19] = магия инициализации (проверка «BKPSRAM уже использовался»)
 *   [RTC_BKP_DR15] = длина лога
 *   [BKPSRAM]      = сами данные (512 байт)
 *
 * ВАЖНО: регистры RTC_BKP_DR0..DR19 — общий ресурс всего проекта.
 * Заняты другим кодом:
 *   DR1 — в main.c/power_modes.c маркер пробуждения из STANDBY
 *   DR6 — в power_modes.c хранение before_ms (время входа в сон)
 *   DR9 — в power_modes.c хранение длительности сна
 * Поэтому логгер использует DR19 и DR15, которые больше нигде
 * в проекте не задействованы. При добавлении новой логики,
 * использующей backup-регистры, сверяйтесь с этим списком!
 */

/* Произвольная "магическая" константа: если при чтении DR19
 * видим именно это значение — считаем, что область лога
 * уже была корректно проинициализирована в прошлых сессиях
 * питания и повторную очистку делать не нужно. */
#define BKP_MAGIC1     0xB5A5C3E1U
#define BKP_LOG_START  (BKPSRAM_BASE)

#define BKP_MAGIC_REG  RTC_BKP_DR19
#define BKP_LEN_REG    RTC_BKP_DR15

/* Работаем через pointer на BKPSRAM напрямую — это обычная
 * область памяти, поэтому не нужны специальные HAL-функции
 * для доступа (в отличие от backup-регистров DRx, которые
 * читаются/пишутся только через HAL_RTCEx_BKUPRead/Write). */
static volatile uint8_t * const bkp_ptr = (volatile uint8_t *)BKP_LOG_START;

void Bkp_Init(void)
{
  /* Включаем тактирование BKPSRAM и сам backup-регулятор питания.
   * Без HAL_PWREx_EnableBkUpReg() содержимое BKPSRAM не будет
   * сохраняться при потере основного питания 1.2В ядра
   * (в STANDBY это особенно критично). */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_RCC_BKPSRAM_CLK_ENABLE();
  HAL_PWREx_EnableBkUpReg();

  if (HAL_RTCEx_BKUPRead(&hrtc, BKP_MAGIC_REG) != BKP_MAGIC1)
  {
    /* Магии нет — значит, либо первый запуск платы вообще,
     * либо backup-домен когда-то обнулялся (см. BACKUPRESET
     * в rtc.c). В обоих случаях данные в BKPSRAM считаем
     * мусором и обнуляем длину лога, затем ставим магию. */
    HAL_RTCEx_BKUPWrite(&hrtc, BKP_LEN_REG, 0);
    HAL_RTCEx_BKUPWrite(&hrtc, BKP_MAGIC_REG, BKP_MAGIC1);

    /* Readback-проверка: убеждаемся, что запись реально прошла */
    if (HAL_RTCEx_BKUPRead(&hrtc, BKP_MAGIC_REG) != BKP_MAGIC1)
    {
      /* Сюда попадаем, если backup-домен не включён/не запитан
         (например, нет батарейки/VBAT и питание домена пропадало).
         В таком случае лог работать не будет, но на функциональность
         остальной программы это не влияет. */
    }
  }
  /* Если магия совпала — ничего не делаем: текущая длина лога
   * (DR15) и данные в BKPSRAM сохранились с прошлой сессии,
   * это основной сценарий работы после STANDBY/сброса. */
}

int Bkp_WriteLog(const void *data, uint32_t len)
{
  if (!data || len == 0) return -1;

  /* Текущее смещение (= текущая длина накопленных данных)
   * берём из backup-регистра — оно переживает любые сбросы. */
  uint32_t cur = HAL_RTCEx_BKUPRead(&hrtc, BKP_LEN_REG);
  if (cur + len > BKP_LOG_BUF_SIZE)
  {
    /* Простая защита от переполнения буфера: не кольцевой
     * буфер в полном смысле (нет wrap-around записи),
     * а просто сброс в начало при нехватке места. */
    cur = 0;
  }

  const uint8_t *src = (const uint8_t *)data;
  for (uint32_t i = 0; i < len; i++)
  {
    bkp_ptr[cur + i] = src[i];
  }

  cur += len;
  /* Сохраняем новую длину лога в backup-регистр, чтобы при
   * следующем вызове (даже после сброса MCU) запись
   * продолжилась с правильного места. */
  HAL_RTCEx_BKUPWrite(&hrtc, BKP_LEN_REG, cur);
  return (int)len;
}

void Bkp_ReadLog(uint32_t offset, void *out, uint32_t len)
{
  /* Простое чтение из BKPSRAM по смещению — вызывающий код
   * сам отвечает за то, чтобы offset+len не выходили за
   * пределы BKP_LOG_BUF_SIZE. */
  uint8_t *dst = (uint8_t *)out;
  for (uint32_t i = 0; i < len; i++)
  {
    dst[i] = bkp_ptr[offset + i];
  }
}

uint32_t Bkp_GetLogLen(void)
{
  /* Текущая накопленная длина лога — хранится в backup-регистре,
   * поэтому доступна сразу после старта, ещё до вызова Bkp_Init
   * (если нужно просто посмотреть, остались ли данные). */
  return HAL_RTCEx_BKUPRead(&hrtc, BKP_LEN_REG);
}
