/* regulator.c
 * Created on: Jun 24, 2026
 * Author: mikhail
 */

#include "regulator.h"

float regulator(regulator_t *reg)
{
    float error = (*reg->target) - (*reg->feedback);


    // Накапливаем интегральную часть
    reg->i_part += error * reg->kI;

    // Anti-windup: клампинг i_part
    if (reg->i_part < reg->output_min)
    {
    	reg->i_part = reg->output_min;
    }

    if (reg->i_part > reg->output_max)
    {
    	reg->i_part = reg->output_max;
    }



    //------------------------------------------------------------------------
    // остановились в видео на 1:27:54
    //нужно ограничивать интегральный коэффицент, иначе он будет расти бесконечно
    if (reg->i_part < - (reg->output_max - reg->output_min))
    {
    	reg->i_part = - (reg->output_max - reg->output_min);
    }
    else if (reg->i_part > (reg->output_max - reg->output_min))
    {
    	reg->i_part = (reg->output_max - reg->output_min);
    }
    //--------------------------------------------------------------



    // Суммарный выход = P + I
    reg->output = error * reg->kP + reg->i_part;


    float d_part = (error - reg->prev_error) * reg->kD;
    reg->prev_error = error;	// Запоминаем предыдущую ошибку
    reg->output += d_part;


    // Клампинг выхода
    if (reg->output < reg->output_min)
    	{
    		reg->output = reg->output_min;
    	}
    if (reg->output > reg->output_max)
    	{

    	reg->i_part = reg->output_max;

    	}

    return reg->output;
}


