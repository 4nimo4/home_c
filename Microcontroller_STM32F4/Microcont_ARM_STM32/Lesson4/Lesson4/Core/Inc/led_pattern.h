/* led_pattern.h */

#ifndef INC_LED_PATTERN_H_
#define INC_LED_PATTERN_H_

#include "main.h"
#include "flash_store.h"   /* FsResult_t */

/* --- Времена индикации (мс) --- */
#define IND_ON_MS                 120    /* «все горят» после записи        */
#define IND_OFF_MS                120    /* «все погасли» после записи      */
#define IND_BLINK_COUNT           3      /* число миганий после записи      */

#define ERASE_BLINK_ON_MS         250    /* «горят» при удержании           */
#define ERASE_BLINK_OFF_MS        250    /* «гаснут» при удержании          */
#define ERASE_DONE_COUNT          6      /* быстрых вспышек после стирания  */
#define ERASE_DONE_ON_MS          80
#define ERASE_DONE_OFF_MS         80

#define ERR_BLINK_COUNT           10     /* быстрых вспышек при ОШИБКЕ      */
#define ERR_ON_MS                 60
#define ERR_OFF_MS                60

void     led_all(uint8_t on);

void     led_pattern_update(void);

/* Паттерн после записи: зависит от результата.
 *   FS_OK / FS_SKIP_SAME_DATA -> 3 ровных мигания;
 *   FS_ERR_*                  -> быстрая серия (сигнал об ошибке). */
void     led_pattern_start_save(FsResult_t res);

/* Паттерн после стирания: FS_OK -> быстрая серия; FS_ERR_ERASE -> ошибка. */
void     led_pattern_start_erase(FsResult_t res);

void     led_pattern_hold_tick(void);
uint8_t  led_pattern_is_active(void);

/* «Живой» индикатор: зелёный PD12 мигает 1 Гц, пока программа работает.
 * Вызывать в while(1), когда led_pattern_is_active() == 0. */
void led_heartbeat_tick(void);

#endif /* INC_LED_PATTERN_H_ */

