/*
 * regulator.h
 *
 *  Created on: Jun 24, 2026
 *      Author: mikhail
 */

#ifndef INC_REGULATOR_H_
#define INC_REGULATOR_H_

typedef struct
{
	//внутри лучше разбить все на отдельные структуры, чтобы было понятно,
	//что к чему относится (например - настройки, выход, коэффиценты т.д.
	float * target;		//целевое значение напряжжения на выходе регулятора
	float * feedback;	//текущее - измереннное значение напряжжения на выходе регулятора
	float kP;			//пропорциональный коэффицент
	float kI;			//интегральный коэффицент
	float output_max;	//предельное значение выхода, которое имеет смысл
	float output_min;	//предельное значение выхода, которое имеет смысл
	float output;		// то куда будем класть выход
	float i_part;		//для хранения интергальной части (накопление)

	//float d_part;
	float kD;			//Дифферинциальная часть
	float prev_error;	//Ошибка - для хранения дифф части
} regulator_t;

float regulator(regulator_t * reg);	//и мы будем передавать указатель на нашу структуру в нашу функцию

#endif /* INC_REGULATOR_H_ */
