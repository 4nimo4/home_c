/*
 * tasks_config.h
 *
 *  Created on: Jun 29, 2026
 *      Author: mikhail
 */

#ifndef INC_TASKS_CONFIG_H_
#define INC_TASKS_CONFIG_H_

#include "stdint.h"

/*
	Вот тут сам пользователь определяет источник тактирования.
	т.к. у нас STM32, то наш источник тактирования uint32_t HAL_GetTick();,
	если будет другой микроконтроллер, у него будет свой источник тактирования
*/

uint32_t HAL_GetTick();//Определили источник тактирования!!!

#define MAX_TASKS 10 //Количество задач, которое мы хотим обеспечивать

#define TICKS_SOURCE HAL_GetTick //вот здесь мы переопределяем источник тактирования HAL_GetTick()
								//для использования любого микроконтроллера
/*
	Если пользователь не определит источник тактирования:
	#define TICKS_SOURCE HAL_GetTick , то у нас будет ошибка компиляции и выйдет сообщение:
	"User MUST define TICKS_SOURCE to use scheduler!!!"
	"Пользователь ДОЛЖЕН определить TICKS_SOURCE для использования планировщика!!!"
*/

#endif /* INC_TASKS_CONFIG_H_ */
