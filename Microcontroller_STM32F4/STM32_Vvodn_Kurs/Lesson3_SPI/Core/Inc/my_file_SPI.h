/*
 * my_file_SPI.h
 *
 *  Created on: May 27, 2026
 *      Author: mikhail
 */

#ifndef INC_MY_FILE_SPI_H_
#define INC_MY_FILE_SPI_H_
#include "main.h"

extern SPI_HandleTypeDef hspi1;
extern SPI_HandleTypeDef hspi2;

void User_SPI_Init(void);						//функция установки CS в неактивное состояние при начальной инициализации
void SPI_CheckStatus(HAL_StatusTypeDef st);		// Проверка статуса HAL-функций SPI
void show_byte_on_leds(uint8_t value); 			//Функция отображения байта на 4 светодиодах (используются младьшие 4 бита)

void User_SPI_1_Bite_Master_Slave();			//Предача-прием одного байта
void User_SPI_Massiv_Bite_Master_Slave();		//Предача-прием массива байт
void User_SPI_Massiv_Bite_Master_Slave_DMA();	//Предача-прием массива байт через DMA

#endif /* INC_MY_FILE_SPI_H_ */
