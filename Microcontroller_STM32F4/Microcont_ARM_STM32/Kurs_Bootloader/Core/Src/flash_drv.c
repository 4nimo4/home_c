/**
  ******************************************************************************
  * @file    flash_drv.c
  * @brief   Драйвер Flash STM32F407.
  ******************************************************************************
  */
#include "flash_drv.h"
#include "stm32f4xx_hal.h"

/* ---- Номер сектора по адресу -------------------------------------------- */
int Flash_GetSector(uint32_t addr)
{
    if (addr < 0x08000000UL || addr >= 0x08100000UL) { return -1; }

    if (addr < 0x08004000UL) return 0;
    if (addr < 0x08008000UL) return 1;
    if (addr < 0x0800C000UL) return 2;
    if (addr < 0x08010000UL) return 3;
    if (addr < 0x08020000UL) return 4;
    if (addr < 0x08040000UL) return 5;
    if (addr < 0x08060000UL) return 6;
    if (addr < 0x08080000UL) return 7;
    if (addr < 0x080A0000UL) return 8;
    if (addr < 0x080C0000UL) return 9;
    if (addr < 0x080E0000UL) return 10;
    return 11;  /* 0x080E0000..0x080FFFFF */
}

/* ---- Стирание диапазона секторов ---------------------------------------- */
FlashDrvStatus_t Flash_EraseRange(uint32_t sector_first, uint32_t sector_last)
{
    if (sector_first > 11 || sector_last > 11 || sector_first > sector_last)
        return FLASH_DRV_ERR_RANGE;

    HAL_FLASH_Unlock();

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP    | FLASH_FLAG_OPERR |
                           FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR|
                           FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase    = FLASH_TYPEERASE_SECTORS;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;   /* 2.7..3.6 V */
    erase.NbSectors    = sector_last - sector_first + 1;
    erase.Sector       = sector_first;

    uint32_t sector_error = 0;
    HAL_StatusTypeDef st = HAL_FLASHEx_Erase(&erase, &sector_error);

    HAL_FLASH_Lock();
    return (st == HAL_OK) ? FLASH_DRV_OK : FLASH_DRV_ERR_ERASE;
}

/* ---- Запись буфера (4-байтными словами) --------------------------------- */
FlashDrvStatus_t Flash_WriteBuffer(uint32_t addr, const uint8_t *src, uint32_t len)
{
    if ((addr & 0x3UL) != 0) { return FLASH_DRV_ERR_RANGE; }

    HAL_FLASH_Unlock();

    FlashDrvStatus_t status = FLASH_DRV_OK;
    uint32_t i = 0;

    while (i < len) {
        /* Собрать 4 байта, недостающие - 0xFF */
        uint32_t word = 0xFFFFFFFFUL;
        for (int b = 0; b < 4; b++) {
            if (i + b < len) {
                word &= ~(0xFFUL << (b * 8));
                word |=  ((uint32_t)src[i + b] << (b * 8));
            }
        }
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, word) != HAL_OK) {
            status = FLASH_DRV_ERR_PROG;
            break;
        }
        i += 4;
    }

    HAL_FLASH_Lock();
    return status;
}

/* ---- Проверка ----------------------------------------------------------- */
FlashDrvStatus_t Flash_Verify(uint32_t addr, const uint8_t *expected, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)addr;
    for (uint32_t i = 0; i < len; i++) {
        if (p[i] != expected[i]) { return FLASH_DRV_ERR_VERIFY; }
    }
    return FLASH_DRV_OK;
}

/* ---- CRC32 (тот же полином, что Hex_CRC32) ------------------------------ */
uint32_t Flash_CRC32(uint32_t addr, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)addr;
    uint32_t crc = 0xFFFFFFFFUL;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint32_t)p[i] << 24;
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80000000UL) ? ((crc << 1) ^ 0x04C11DB7UL) : (crc << 1);
        }
    }
    return crc & 0xFFFFFFFFUL;
}
