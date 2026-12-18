/*
 * tasks.h
 *
 *  Created on: Jun 27, 2026
 *      Author: mikhail
 */

#ifndef INC_TASKS_H_
#define INC_TASKS_H_

#include "stdint.h"
#include "tasks_config.h"

#ifndef MAX_TASKS
#define MAX_TASKS 10
#endif

#ifndef TICKS_SOURCE
#error "User MUST define TICKS_SOURCE to use scheduler!!!"
/*
	Если пользователь не определит источник тактирования:
	#define TICKS_SOURCE HAL_GetTick , то у нас будет ошибка компиляции и выйдет сообщение:
	"User MUST define TICKS_SOURCE to use scheduler!!!"
	"Пользователь ДОЛЖЕН определить TICKS_SOURCE для использования планировщика!!!"
*/
#endif

typedef void (* task_function_t)();

typedef struct
{
	task_function_t function;
	uint32_t timestamp;
	uint32_t delay;
}task_t;

void scheduler_run();
void scheduler_delay(uint32_t delay);
int scheduler_add(task_function_t function);

#endif /* INC_TASKS_H_ */
