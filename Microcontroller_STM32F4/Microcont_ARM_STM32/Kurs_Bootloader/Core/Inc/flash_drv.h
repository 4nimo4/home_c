/**
  ******************************************************************************
  * @file    flash_drv.h
  * @brief   Минимальный драйвер внутренней Flash STM32F407 для загрузчика:
  *          стирание секторов, запись 32-битными словами, CRC32.
  ******************************************************************************
  */
#ifndef FLASH_DRV_H
#define FLASH_DRV_H

#include <stdint.h>

/* Базовые адреса STM32F407VG ---------------------------------------------- */
#define FLASH_SECTOR_SIZE_16K    (16UL  * 1024UL)
#define FLASH_SECTOR_SIZE_64K    (64UL  * 1024UL)
#define FLASH_SECTOR_SIZE_128K   (128UL * 1024UL)

/* Коды возврата ----------------------------------------------------------- */
typedef enum {
    FLASH_DRV_OK        = 0,
    FLASH_DRV_ERR_UNLOCK = -1,
    FLASH_DRV_ERR_ERASE  = -2,
    FLASH_DRV_ERR_PROG   = -3,
    FLASH_DRV_ERR_VERIFY = -4,
    FLASH_DRV_ERR_RANGE  = -5
} FlashDrvStatus_t;

/**
  * @brief  Вернуть номер сектора по адресу.
  * @param  addr Адрес во Flash (0x08000000..0x080FFFFF).
  * @retval 0..11 — номер сектора, -1 — адрес вне Flash.
  *
  * Таблица STM32F407VG (1 МБ):
  STM32F407VG (1 МБ, dual bank disabled, single bank):

	Sector	Размер		Начало			Конец
	0		16 КБ		0x08000000		0x08004000 - Bootloader
	1		16 КБ		0x08004000		0x08008000 - Bootloader
	2		16 КБ		0x08008000		0x0800C000 - приложение
	3		16 КБ		0x0800C000		0x08010000
	4		64 КБ		0x08010000		0x08020000
	5		128 КБ		0x08020000		0x08040000
	6		128 КБ		0x08040000		0x08060000
	7		128 КБ		0x08060000		0x08080000
	8		128 КБ		0x08080000		0x080A0000
	9		128 КБ		0x080A0000		0x080C0000
	10		128 КБ		0x080C0000		0x080E0000
	11		128 КБ		0x080E0000		0x08100000 - Журнал сбросов
	Итого: 4×16 + 64 + 7×128 = 64 + 64 + 896 = 1024 КБ. Это по RM0090.
  */
int Flash_GetSector(uint32_t addr);

/**
  * @brief  Стереть диапазон секторов [sector_first .. sector_last] включительно.
  *
  * ВАЖНО: стирание — долгая операция (~1 c на 128-КБ сектор). MCU на время
  *        стирания не отвечает на UART. Планируйте обновление с запасом.
  */
FlashDrvStatus_t Flash_EraseRange(uint32_t sector_first, uint32_t sector_last);

/**
  * @brief  Записать буфер в Flash по адресу addr. Адрес должен быть выровнен
  *         на 4 байта, длина кратна 4 байтам. Сектор(а) должны быть заранее
  *         стёрты.
  */
FlashDrvStatus_t Flash_WriteBuffer(uint32_t addr, const uint8_t *src, uint32_t len);

/**
  * @brief  Проверить, что по адресу addr лежит ожидаемое значение (побайтово).
  * @retval FLASH_DRV_OK — совпадает, FLASH_DRV_ERR_VERIFY — расхождение.
  */
FlashDrvStatus_t Flash_Verify(uint32_t addr, const uint8_t *expected, uint32_t len);

/**
  * @brief  Посчитать CRC32 (тот же полином, что Hex_CRC32) по диапазону Flash.
  */
uint32_t Flash_CRC32(uint32_t addr, uint32_t len);

#endif /* FLASH_DRV_H */
