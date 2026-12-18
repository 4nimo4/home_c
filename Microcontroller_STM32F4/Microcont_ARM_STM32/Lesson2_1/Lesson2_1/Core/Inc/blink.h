/*
 * blink.h
 */

#ifndef INC_BLINK_H_
#define INC_BLINK_H_

#include "main.h"		/* даёт uint32_t, HAL, GPIOD, GPIO_PIN_x */

/* --- Фазы работы --- */
typedef enum {
    PHASE_ORANGE = 0,
    PHASE_RED,
    PHASE_BLUE,
	PHASE_GREEN,
    PHASE_PAUSE,
    PHASE_COUNT
} BlinkPhase_t;

/* Параметры времени (мс) */
#define T_ON          60   /* сколько горит каждый цвет */
#define T_GAP         5    /* пауза между цветами (когда всё выключено) */
#define T_PAUSE       500  /* пауза после полного круга */

void blink(void);

#endif /* INC_BLINK_H_ */
