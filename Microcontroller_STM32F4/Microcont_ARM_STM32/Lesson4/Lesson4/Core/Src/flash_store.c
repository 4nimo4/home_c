/*
 * flash_store.c
 * ============================================================================
 *  Чистый модуль работы с Flash (Sector 11). Кнопок и LED здесь НЕТ.
 *
 *  ПОЧЕМУ ИМЕННО ТАК (журнальная запись без стирания):
 *    Flash в F4 может менять биты только 1 -> 0, обратно (0 -> 1) — нет.
 *    Чтобы «переписать» — сначала СТЕРЕТЬ. Стирать 128 КБ на каждое нажатие
 *    расточительно (ресурс ~10 000 циклов). Поэтому сектор поделён на 4096
 *    слотов по 32 байта, пишем в следующий свободный, стираем только когда
 *    места нет. Ресурс ~10 000 * 4096 = ~40 млн записей.
 * ============================================================================
 */

#include "flash_store.h"
#include <string.h>     /* memcmp() / memcpy() / memset() */

/* ============================================================================
 *  НИЗКОУРОВНЕВЫЙ ДОСТУП К СЛОТАМ
 * ==========================================================================*/

/* Возвращает УКАЗАТЕЛЬ на запись № index внутри Flash.
 *   адрес = база сектора + index * размер записи
 *
 *  ПАРАМЕТРЫ:
 *    index — номер слота (0 .. RECORD_MAX_COUNT-1).
 *
 *  ВАЖНО:
 *    - это адрес во FLASH, поэтому тип const: через указатель можно только
 *      ЧИТАТЬ. Писать сюда «обычным» присваиванием нельзя — Flash требует
 *      HAL_FLASH_Program и предварительного стирания;
 *    - используем inline: функция крошечная, вызов «разворачивается» в месте
 *      использования — без накладных расходов на вызов в горячем цикле. */
static inline const ResetUnion_t *slot_at(uint32_t index)
{
    return (const ResetUnion_t *)(FLASH_USER_SECTOR_ADDR + index * RECORD_SIZE);
}

/* Низкоуровневое стирание Sector 11.
 *
 *  СТИРАНИЕ СТИРАЕТ ВЕСЬ СЕКТОР СРАЗУ (все 128 КБ -> 0xFF). Именно поэтому
 *  сектор зарезервирован целиком под данные и лежит отдельно от кода:
 *  стирать его во время работы программы безопасно, код не пострадает.
 *
 *  TypeErase    — стираем посекторно (не массовое стирание всего чипа!).
 *  VoltageRange — Range 3 соответствует питанию 2.7..3.6 В (наша плата).
 *                 Неверный диапазон даёт ошибку/сбой записи.
 *  Sector       — номер нашего сектора (11), На F407VG это адрес 0x080E0000.
 *  NbSectors    — стираем один сектор.
 *
 *  sector_error — выходной параметр HAL: номер «проблемного» сектора, если
 *                 стирание не удалось. Нам не нужен, но HAL его требует.
 *
 *  ВОЗВРАТ: FS_OK либо FS_ERR_ERASE. */
static FsResult_t erase_user_sector(void)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t sector_error = 0;

    erase.TypeErase    = FLASH_TYPEERASE_SECTORS;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    erase.Sector       = FLASH_USER_SECTOR_NUM;
    erase.NbSectors    = 1;

    if (HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK)
        return FS_ERR_ERASE;

    return FS_OK;
}

/* Запись 32 байт в слот № index ПО СЛОВАМ (по 4 байта за раз).
 *
 *  ПРЕДУСЛОВИЯ (выполняет вызывающий):
 *    - сектор РАЗБЛОКИРОВАН (HAL_FLASH_Unlock) — иначе HAL_FLASH_Program
 *      вернёт ошибку;
 *    - ячейки слота СТЁРТЫ (все 0xFF) — писать можно только 1->0. Если
 *      в слоте уже есть единичные нули, запись «наложится» и данные испортятся.
 *
 *  ПОЧЕМУ ПО СЛОВАМ, А НЕ БАЙТАМ:
 *    На F4 минимальная программируемая единица — слово (32 бита). Пишем
 *    словами — это быстрее и соответствует HAL (FLASH_TYPEPROGRAM_WORD).
 *
 *  ВОЗВРАТ: FS_OK либо FS_ERR_PROGRAM (сбой на любом шаге). */
static FsResult_t program_slot(uint32_t index, const ResetUnion_t *data)
{
    uint32_t base = FLASH_USER_SECTOR_ADDR + index * RECORD_SIZE;

    for (uint32_t i = 0; i < RECORD_WORDS; i++)
    {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,
                              base + i * 4,
                              data->words[i]) != HAL_OK)
            return FS_ERR_PROGRAM;
    }
    return FS_OK;
}

/* ============================================================================
 *  ПРИНУДИТЕЛЬНОЕ СТИРАНИЕ ВСЕГО СЕКТОРА ДАННЫХ
 * ----------------------------------------------------------------------------
 *  Вызывается из button.c по длинному удержанию кнопки. Просто разблокировали
 *  Flash, стёрли сектор, заперли обратно. Возвращаем FS_OK / FS_ERR_ERASE.
 * ==========================================================================*/
FsResult_t flash_store_erase_all(void)
{
    HAL_FLASH_Unlock();
    FsResult_t r = erase_user_sector();
    HAL_FLASH_Lock();
    return r;
}

/* ============================================================================
 *  ЖУРНАЛ СБРОСОВ (Задача 1)
 * ==========================================================================*/

/* Слот «пуст», если все слова = 0xFFFFFFFF (стерётся во Flash). */
static uint8_t ref_slot_is_erased(const ResetUnion_t *s)
{
    for (uint32_t i = 0; i < RECORD_WORDS; i++)
        if (s->words[i] != 0xFFFFFFFFUL) return 0;
    return 1;
}

static uint32_t ref_find_first_free_slot(void)
{
    for (uint32_t i = 0; i < RECORD_MAX_COUNT; i++)
    {
        const ResetUnion_t *s = (const ResetUnion_t *)slot_at(i);

        if (ref_slot_is_erased(s))     return i;    /* чисто -> пишем сюда       */

        /* Занято записью. Единственный валидный тип теперь — RESET_MAGIC. */
                if (s->rec.magic == RESET_MAGIC)
            continue;

        return RECORD_MAX_COUNT;                    /* реально мусор -> стереть */
    }
    return RECORD_MAX_COUNT;                        /* места нет -> стереть     */
}

FsResult_t flash_reset_store_write(const ResetUnion_t *data)
{
    if (data == NULL) return FS_ERR_PROGRAM;

    HAL_FLASH_Unlock();

    uint32_t free_slot = ref_find_first_free_slot();

    /* Дубль: та же запись, что и предыдущая? */
    if (free_slot > 0)
    {
        const ResetUnion_t *last = (const ResetUnion_t *)slot_at(free_slot - 1);
        if (!ref_slot_is_erased(last) &&
            memcmp(last->bytes, data->bytes, RECORD_SIZE) == 0)
        {
            HAL_FLASH_Lock();
            return FS_SKIP_SAME_DATA;
        }
    }

    if (free_slot >= RECORD_MAX_COUNT)
    {
        FsResult_t r = erase_user_sector();
        if (r != FS_OK) { HAL_FLASH_Lock(); return r; }
        free_slot = 0;
    }

    FsResult_t r = program_slot(free_slot, data);
    HAL_FLASH_Lock();
    return r;
}

uint16_t flash_reset_store_read_last(ResetUnion_t *out)
{
    if (out == NULL) return 0;

    uint32_t free_slot = ref_find_first_free_slot();
    uint16_t count = 0;
    uint32_t last_idx = 0;
    uint8_t  found = 0;

    for (uint32_t i = 0; i < free_slot; i++)
    {
        const ResetRecord_t *r = (const ResetRecord_t *)slot_at(i);
        if (r->magic == RESET_MAGIC)
        {
            count++;
            last_idx = i;   /* запоминаем позицию последней reset-записи */
            found = 1;
        }
    }

    if (found)
    {
    	const ResetUnion_t *src = slot_at(last_idx);  /* а не free_slot-1 ! */
        memcpy(out->bytes, src->bytes, RECORD_SIZE);
    }
    return count;
}


