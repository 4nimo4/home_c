/*
 * tasks.c
 *
 *  Created on: Jun 27, 2026
 *      Author: mikhail
 */
#include "tasks.h"
#include "stdint.h"

//сделаем их static, в этом случае эти переменные не видны за пределами файла
//в котором они расположены
static int tasks_count = 0;		//счетчик задач
static int current_task = 0;		//счетчик задач

task_t tasks[MAX_TASKS] = {0}; // массив задач

void scheduler_delay(uint32_t d)	//Задержка
{
	tasks[current_task].delay = d;
}
//-----------------------------------------------------------------------------------
//queue_remove(&q1, 0);   // удалит первый '0'
//queue_clear(&q1);       // очистит всё
//-----------------------------------------------------------------------------------

int scheduler_add(task_function_t f)		//Добавление задачи
{
	if(tasks_count < MAX_TASKS - 1 && f)
	{
		tasks[tasks_count].function = f;
		tasks[tasks_count].timestamp = TICKS_SOURCE();
		tasks_count++;
	}
	return tasks_count;
}

void scheduler_run()		//Планировщик задач
{
	for(current_task = 0; current_task < MAX_TASKS; current_task++)
	{
		 if(	 HAL_GetTick() - tasks[current_task].timestamp >= tasks[current_task].delay
			  && tasks[current_task].function)
		{
			 tasks[current_task].function();
			 tasks[current_task].timestamp = TICKS_SOURCE();//сохраняем время, либо после выполнения
		 }
	 }
}
