/*
 * my_file_I2C.h
 *
 *  Created on: May 28, 2026
 *      Author: mikhail
 */

#ifndef INC_MY_FILE_I2C_H_
#define INC_MY_FILE_I2C_H_

#include "main.h"



void User_I2C_Init(void);										//функция пустая

void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c);		//Колбэк SlaveTx:
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c);		//Колбэк SlaveRx:
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c);		//Колбэк MasterTx:
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c);		//Колбэк MasterRx:

void I2C_CheckStatus(HAL_StatusTypeDef st);						// Проверка статуса HAL-функций I2C
void show_byte_on_leds_I2C(uint8_t value); 						//Функция отображения байта на 4 светодиодах (используются младьшие 4 бита)

uint8_t User_WaitFlagTimeout(volatile uint8_t *flag, uint32_t timeout_ms); //Таймаут ожидания

void User_I2C_1_Bite_Master_Slave();							//Предача-прием одного байта
void User_I2C_Massiv_Bite_Master_Slave();						//Предача-прием массива байт
void User_I2C_Massiv_Bite_Master_Slave_DMA();					//Предача-прием массива байт через DMA

#endif /* INC_MY_FILE_I2C_H_ */
