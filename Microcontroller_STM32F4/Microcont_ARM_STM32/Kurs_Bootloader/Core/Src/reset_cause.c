/**
  ******************************************************************************
  * @file    reset_cause.c
  * @brief   Числовой журнал причин сброса в Sector 11 (0x080E0000).
  ******************************************************************************
  */
#include "reset_cause.h"
#include "board_config.h"
#include "flash_drv.h"
#include "boot_leds.h"
#include "stm32f4xx_hal.h"
#include <string.h>

//=============================================================================
   //Диагностика
//=============================================================================
/*
uint32_t Dbg_Slot            = 0xDEADBEEF;
uint32_t Dbg_Addr            = 0xDEADBEEF;
uint32_t Dbg_MagicWritten    = 0xDEADBEEF;
uint32_t Dbg_MagicReadBack   = 0xDEADBEEF;
uint32_t Dbg_MagicViaMemcpy  = 0xDEADBEEF;
uint32_t Dbg_FreeSlotAfter   = 0xDEADBEEF;
uint32_t Dbg_ReadLastIter1  = 0xDEADBEEF;
uint32_t Dbg_ReadLastIter2   = 0xDEADBEEF; */
//=============================================================================

/* --- Внутреннее состояние ------------------------------------------------- */
static uint32_t s_flags        = 0;
static uint32_t s_boot_count   = 0;    /* кэш после чтения журнала */
static bool     s_log_ready    = false;



/* --- Поиск первого свободного слота -------------------------------------- */
static uint32_t find_free_slot(void)
{
    for (uint32_t i = 0; i < RESET_LOG_SIZE / RESET_RECORD_SIZE; i++) {
        uint32_t addr = RESET_LOG_BASE + i * RESET_RECORD_SIZE;
        uint32_t magic;
        memcpy(&magic, (const void*)addr, sizeof(magic));
        if (magic == 0xFFFFFFFFUL) { return i; }
    }
    return 0xFFFFFFFFUL;   /* журнал переполнен — нужно стереть Sector 11 */
}

uint32_t ResetCause_GetBootCount(void)
{
	return s_boot_count;
}

/* --- Общие функции ------------------------------------------------------- */
void ResetCause_Detect(uint32_t *p_flags)
{
    s_flags = RCC->CSR;
    if (p_flags) { *p_flags = s_flags; }

    /* Очистить: RMVF = 1, инициализация после сброса */
    __HAL_RCC_CLEAR_RESET_FLAGS();

    /* Начинаем кэш boot_count с «прочитать» (если запись есть) */
    ResetRecord_t last;
    if (ResetCause_ReadLast(&last)) {
        s_boot_count = last.boot_count;
    } else {
        s_boot_count = 0;
    }
    s_log_ready = true;
}

ResetKind_t ResetCause_GetKind(void)
{
    if (s_flags & RCC_CSR_IWDGRSTF) { return RESET_KIND_IWDG; }
    if (s_flags & RCC_CSR_WWDGRSTF) { return RESET_KIND_WWDG; }
    if (s_flags & RCC_CSR_SFTRSTF)  { return RESET_KIND_SOFTWARE; }
    if (s_flags & RCC_CSR_PORRSTF)  { return RESET_KIND_POWER_ON; }
    if (s_flags & RCC_CSR_PINRSTF)  { return RESET_KIND_PIN; }
    if (s_flags & RCC_CSR_BORRSTF)  { return RESET_KIND_BOR; }
    if (s_flags & RCC_CSR_LPWRRSTF) { return RESET_KIND_LOW_POWER; }
    return RESET_KIND_UNKNOWN;
}

uint32_t ResetCause_GetFlags(void)
{
	return s_flags;
}

bool ResetCause_ReadLast(ResetRecord_t *out)
{
    if (!out) { return false; }

    ResetRecord_t last;
    ResetRecord_t tmp;
    bool found = false;

    for (uint32_t i = 0; i < RESET_LOG_SIZE / RESET_RECORD_SIZE; i++) {
        uint32_t addr = RESET_LOG_BASE + i * RESET_RECORD_SIZE;
        memcpy(&tmp, (const void*)addr, sizeof(tmp));

//=============================================================================
           //Диагностика
//=============================================================================
/*    if (i == 0) { Dbg_ReadLastIter1 = tmp.magic; }
        if (i == 1) { Dbg_ReadLastIter2 = tmp.magic; }    */
//=============================================================================

        if (tmp.magic == RESET_RECORD_MAGIC) {
            if (!found || tmp.boot_count > last.boot_count) {
                last  = tmp;
                found = true;
            }
        }
        /* ← без else { break; } : мусор просто игнорируется */
    }
    if (!found) { return false; }
    *out = last;
    return true;
}

bool ResetCause_SaveToFlash(void)
{
//=============================================================================
	   //Диагностика
//=============================================================================
/*	Dbg_Slot = 0xAAAAAAAA;  */ // метка «вошли в SaveToFlash»
//=============================================================================
	if (!s_log_ready) { return false; }

    uint32_t slot = find_free_slot();
    if (slot == 0xFFFFFFFFUL) {
        /* Журнал полон — стираем Sector 11 и пишем с нуля */
        if (Flash_EraseRange(11, 11) != FLASH_DRV_OK) { return false; }
        slot = 0;
    }

    ResetRecord_t rec = {0};
    rec.magic        = RESET_RECORD_MAGIC;
    rec.boot_count   = s_boot_count + 1;
    rec.reset_flags  = (uint16_t)(s_flags & 0xFFFFu);
    rec.boot_version = BOOT_FW_VERSION;
    rec.tick_ms      = HAL_GetTick();

    uint32_t addr = RESET_LOG_BASE + slot * RESET_RECORD_SIZE;
    if (Flash_WriteBuffer(addr, (const uint8_t*)&rec, sizeof(rec)) != FLASH_DRV_OK) {
        return false;
    }
    if (Flash_Verify(addr, (const uint8_t*)&rec, sizeof(rec)) != FLASH_DRV_OK) {
        return false;
    }
    s_boot_count = rec.boot_count;
//=============================================================================
   //Диагностика
//=============================================================================
/*    Dbg_Slot           = slot;
    Dbg_Addr           = addr;
    Dbg_MagicWritten   = rec.magic;
    Dbg_MagicReadBack  = *(volatile uint32_t*)addr;
    {
        ResetRecord_t tmp2;
        memcpy(&tmp2, (const void*)addr, sizeof(tmp2));
        Dbg_MagicViaMemcpy = tmp2.magic;
    }
    Dbg_FreeSlotAfter  = find_free_slot(); */
//================================================================================
    return true;
}

void ResetCause_ShowLed(void)
{
    uint16_t pin;
    switch (ResetCause_GetKind()) {
        case RESET_KIND_IWDG:      pin = BOOT_LED_RED_PIN;    break;  /* Red */
        case RESET_KIND_POWER_ON:  pin = BOOT_LED_GREEN_PIN;  break;  /* Green */
        case RESET_KIND_PIN:       pin = BOOT_LED_GREEN_PIN;  break;  /* Green */
        case RESET_KIND_SOFTWARE:  pin = BOOT_LED_ORANGE_PIN; break;  /* Orange */
        case RESET_KIND_WWDG:      pin = BOOT_LED_RED_PIN;    break;  /* Red */
        default:                   pin = BOOT_LED_BLUE_PIN;   break;  /* Blue */
    }
    BootLed_Blink(pin, 800);
}

bool ResetCause_EraseLog(void)
{
    return (Flash_EraseRange(11, 11) == FLASH_DRV_OK);
}
