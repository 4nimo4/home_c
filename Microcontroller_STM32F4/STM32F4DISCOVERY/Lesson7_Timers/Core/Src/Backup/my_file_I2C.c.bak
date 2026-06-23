/*
 * my_file_I2C.c
 *
 *  Created on: May 28, 2026
 *      Author: mikhail
 *
 * //-----------------------------------------------------------------------------------------------------
	//ЗАДАНИЕ И СХЕМА ПОДКЛЮЧЕНИЯ I2C
	//-----------------------------------------------------------------------------------------------------
	 * Необходимо на одном микроконтроллере настроить master I2C и slave I2C и передать и принять
	 * 1. Один байт
	 * 2. Массив байт
	 * 3. Массив байт,с использованием DMA
	 *
	 * Сондинения схемы (I2C1 – master, I2C3 – slave) такие:
	 *
	 *На самой STM32F4DISCOVERY специальных «перемычек» для связи I2C1↔I2C3 нет, всё делается проводками между контактами разъёмов

		Функция			Master (I2C1)				Slave (I2C3)				Как соединить на плате
		-------			-------------				------------				----------------------
		I2C1_SCL		PB6 (I2C1_SCL)				PA8 (I2C3_SCL)				провод PB6 → PA8
		I2C1_SDA		PB9 (I2C1_SDA)				PC9 (I2C3_SDA)				провод PB9 → PC9
	 *
	//-----------------------------------------------------------------------------------------------------
 */

#include "my_file_I2C.h"
#include <string.h>

// I2C1 - master, I2C3 - slave
extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef hi2c3;

// адрес слейва: берем тот, что задали в CubeMX (Primary slave address для I2C3)
// ВАЖНО: HAL ждёт 8‑битный адрес, поэтому 7‑битный нужно << 1
#define I2C3_SLAVE_ADDR  (0x3C << 1)   // 0x3C из CubeMX -> HAL ждёт 8‑битный

// один байт
uint8_t i2c_masterTx = 0xA5;
uint8_t i2c_masterRx = 0x00;

uint8_t i2c_slaveTx  = 0x3C;
uint8_t i2c_slaveRx  = 0x00;

volatile uint8_t i2c_f_slaveRx = 0;   // флаг слейв принял байт
volatile uint8_t i2c_f_slaveTx = 0;   // флаг слейв передал байт
volatile uint8_t i2c_f_masterRx = 0;   // флаг мастер принял байт
volatile uint8_t i2c_f_masterTx = 0;   // флаг мастер передал байт

// массивы
#define I2C_BUF_LEN  8

uint8_t i2c_masterTxBuf[I2C_BUF_LEN] = {0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88};
uint8_t i2c_masterRxBuf[I2C_BUF_LEN] = {0};

uint8_t i2c_slaveTxBuf[I2C_BUF_LEN]  = {0xAA,0xBB,0xCC,0xDD,0xEE,0xF0,0x0F,0x55};
uint8_t i2c_slaveRxBuf[I2C_BUF_LEN]  = {0};

 void User_I2C_Init(void)
 {
     // специально ничего не делаем — всё уже настроено CubeMX
     // можно добавить сюда проверки
 }

void User_I2C_1_Bite_Master_Slave(void)	//Предача-прием одного байта
{
	HAL_StatusTypeDef st; // переменная для хранения статуса выполнения функции HAL (HAL_OK, HAL_ERROR, HAL_BUSY и т.п.)

	// очистить буферы приёма
     i2c_masterRx = 0x00;
     i2c_slaveRx  = 0x00;

	// Сброс флагов
	i2c_f_slaveRx = 0;   // флаг слейв принял байт
	i2c_f_slaveTx = 0;   // флаг слейв передал байт
	i2c_f_masterRx = 0;   // флаг мастер принял байт
	i2c_f_masterTx = 0;   // флаг мастер передал байт

	 // 1) SLAVE (I2C3) — подготовиться принять 1 байт от мастера (через IT)
    st = HAL_I2C_Slave_Receive_IT(&hi2c3, &i2c_slaveRx, 1);
    I2C_CheckStatus(st);  // проверка HAL_OK / HAL_BUSY / HAL_ERROR и т.п.

    // 2) MASTER (I2C1) — передать байт слейву (через IT)
    st = HAL_I2C_Master_Transmit_IT(&hi2c1,
                                    I2C3_SLAVE_ADDR,   // 8‑битный адрес слейва (0x3C << 1)
                                    &i2c_masterTx,     // байт, который шлёт мастер
                                    1);                // длина = 1 байт
    I2C_CheckStatus(st);

    // 2.1) ждём, пока мастер закончит передачу (по колбэку MasterTx)
    if (!User_WaitFlagTimeout(&i2c_f_masterTx, 500)) { Error_Handler(); }
    i2c_f_masterTx = 0;

    // 2.2) ждём, пока слейв закончит приём (по колбэку SlaveRx)
    if (!User_WaitFlagTimeout(&i2c_f_slaveRx, 500)) { Error_Handler(); }
    i2c_f_slaveRx = 0;

    // --- На этом этапе:
    // i2c_slaveRx должен содержать тот байт, который послал мастер (i2c_masterTx) ---

    // 3) SLAVE (I2C3) — передача своего байта мастеру (через IT)
    st = HAL_I2C_Slave_Transmit_IT(&hi2c3, &i2c_slaveTx, 1);
    I2C_CheckStatus(st);

    // 4) MASTER (I2C1) — принять байт от слейва (через IT)
    st = HAL_I2C_Master_Receive_IT(&hi2c1,
                                   I2C3_SLAVE_ADDR,   // тот же адрес слейва
                                   &i2c_masterRx,     // сюда мастер примет байт
                                   1);                // длина = 1 байт
    I2C_CheckStatus(st);

    // 4.1) Ждём окончания приёма мастером (MasterRx колбэк)
    if (!User_WaitFlagTimeout(&i2c_f_masterRx, 500)) { Error_Handler(); }
    i2c_f_masterRx = 0;

    // 4.2) Ждём окончания передачи слейвом (SlaveTx колбэк)
    if (!User_WaitFlagTimeout(&i2c_f_slaveTx, 500)) { Error_Handler(); }
    i2c_f_slaveTx = 0;

    // 5) показать на светодиодах то, что принял МАСТЕР
    show_byte_on_leds_I2C(i2c_masterRx);
}

// Ожидание установки флага с таймаутом
// flag       - указатель на флаг (volatile uint8_t *)
// timeout_ms - максимальное время ожидания в миллисекундах
// Возврат: 1 - флаг стал 1 до таймаута, 0 - таймаут
uint8_t User_WaitFlagTimeout(volatile uint8_t *flag, uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    while (!(*flag))
    {
        if ((HAL_GetTick() - t0) > timeout_ms)
        {
            return 0;  // таймаут
        }
    }
    return 1;          // ок
}

//---------------------------------------------------------------------
//Обработчики прерываний I2C
//---------------------------------------------------------------------
//Колбэк SlaveRx:
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C3)
    {
    	i2c_f_slaveRx = 1;
    }
}

//Колбэк SlaveTx:
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C3)
    {
    	i2c_f_slaveTx = 1;
    }
}

//Колбэк MasterTx:
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
	if (hi2c->Instance == I2C1)
	   {
		i2c_f_masterTx = 1;
	   }
}

//Колбэк MasterRx:
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
	if (hi2c->Instance == I2C1)
	   {
		i2c_f_masterRx = 1;
	   }
}
//---------------------------------------------------------------------


void User_I2C_Massiv_Bite_Master_Slave(void)	// Передача–приём массива байт, всё через IT
{
	HAL_StatusTypeDef st;

	// 0) Сброс флагов
    i2c_f_slaveRx  = 0;
    i2c_f_slaveTx  = 0;
    i2c_f_masterRx = 0;
    i2c_f_masterTx = 0;

    // очистить буферы приёма
     memset(i2c_masterRxBuf, 0, I2C_BUF_LEN);
     memset(i2c_slaveRxBuf,  0, I2C_BUF_LEN);

    // ----------------- ЭТАП 1: master -> slave -----------------

    // 1.1) SLAVE (I2C3) — подготовиться принять массив от мастера (через IT)
    st = HAL_I2C_Slave_Receive_IT(&hi2c3, i2c_slaveRxBuf, I2C_BUF_LEN);
    I2C_CheckStatus(st);

    // 1.2) MASTER (I2C1) — передать массив слейву (через IT)
    st = HAL_I2C_Master_Transmit_IT(&hi2c1,
                                    I2C3_SLAVE_ADDR,    // адрес слейва (0x3C << 1)
                                    i2c_masterTxBuf,    // буфер, который шлёт мастер
                                    I2C_BUF_LEN);       // длина массива
    I2C_CheckStatus(st);

    // 1.3) ждём окончания передачи мастером
    if (!User_WaitFlagTimeout(&i2c_f_masterTx, 2000))   // таймаут 2 с
    {
        Error_Handler();
    }
    i2c_f_masterTx = 0;

    // 1.4) ждём окончания приёма слейвом
    if (!User_WaitFlagTimeout(&i2c_f_slaveRx, 2000))
    {
        Error_Handler();
    }
    i2c_f_slaveRx = 0;

    // --- На этом этапе:
    // i2c_slaveRxBuf содержит массив, который послал мастер (i2c_masterTxBuf) ---

    // ----------------- ЭТАП 2: slave -> master -----------------

    // 2.1) SLAVE (I2C3) — подготовиться передать массив мастеру (через IT)
    st = HAL_I2C_Slave_Transmit_IT(&hi2c3, i2c_slaveTxBuf, I2C_BUF_LEN);
    I2C_CheckStatus(st);

    // 2.2) MASTER (I2C1) — подготовиться принять массив от слейва (через IT)
    st = HAL_I2C_Master_Receive_IT(&hi2c1,
                                   I2C3_SLAVE_ADDR,     // тот же адрес слейва
                                   i2c_masterRxBuf,     // сюда мастер примет массив
                                   I2C_BUF_LEN);        // длина массива
    I2C_CheckStatus(st);

    // 2.3) ждём окончания приёма мастером
    if (!User_WaitFlagTimeout(&i2c_f_masterRx, 2000))
    {
        Error_Handler();
    }
    i2c_f_masterRx = 0;

    // 2.4) ждём окончания передачи слейвом
    if (!User_WaitFlagTimeout(&i2c_f_slaveTx, 2000))
    {
        Error_Handler();
    }
    i2c_f_slaveTx = 0;

    // ----------------- РЕЗУЛЬТАТ -----------------

    // для наглядности — покажем последний принятый байт на светодиодах
    show_byte_on_leds_I2C(i2c_masterRxBuf[I2C_BUF_LEN - 1]);
}

void User_I2C_Massiv_Bite_Master_Slave_DMA() //Предача-прием массива байт через DMA
{
	HAL_StatusTypeDef st;

    // 0) Сброс флагов
    i2c_f_slaveRx  = 0;
    i2c_f_slaveTx  = 0;
    i2c_f_masterRx = 0;
    i2c_f_masterTx = 0;

    // очистить буферы приёма
     memset(i2c_masterRxBuf, 0, I2C_BUF_LEN);
     memset(i2c_slaveRxBuf,  0, I2C_BUF_LEN);

    // ----------------- ЭТАП 1: master -> slave (через DMA) -----------------

    // 1.1) SLAVE (I2C3) — подготовиться принять массив от мастера (DMA)
    st = HAL_I2C_Slave_Receive_DMA(&hi2c3, i2c_slaveRxBuf, I2C_BUF_LEN);
    I2C_CheckStatus(st);

    // 1.2) MASTER (I2C1) — передать массив слейву (DMA)
    st = HAL_I2C_Master_Transmit_DMA(&hi2c1,
                                     I2C3_SLAVE_ADDR,   // адрес слейва (0x3C << 1)
                                     i2c_masterTxBuf,   // буфер, который шлёт мастер
                                     I2C_BUF_LEN);      // длина массива
    I2C_CheckStatus(st);

    // 1.3) ждём окончания передачи мастером (MasterTx колбэк)
    if (!User_WaitFlagTimeout(&i2c_f_masterTx, 2000))
    {
        Error_Handler();
    }
    i2c_f_masterTx = 0;

    // 1.4) ждём окончания приёма слейвом (SlaveRx колбэк)
    if (!User_WaitFlagTimeout(&i2c_f_slaveRx, 2000))
    {
        Error_Handler();
    }
    i2c_f_slaveRx = 0;

    // --- На этом этапе:
    // i2c_slaveRxBuf содержит массив, который послал мастер (i2c_masterTxBuf) ---

    // ----------------- ЭТАП 2: slave -> master (через DMA) -----------------

    // 2.1) SLAVE (I2C3) — подготовиться передать массив мастеру (DMA)
    st = HAL_I2C_Slave_Transmit_DMA(&hi2c3, i2c_slaveTxBuf, I2C_BUF_LEN);
    I2C_CheckStatus(st);

    // 2.2) MASTER (I2C1) — подготовиться принять массив от слейва (DMA)
    st = HAL_I2C_Master_Receive_DMA(&hi2c1,
                                    I2C3_SLAVE_ADDR,    // тот же адрес слейва
                                    i2c_masterRxBuf,    // сюда мастер примет массив
                                    I2C_BUF_LEN);       // длина массива
    I2C_CheckStatus(st);

    // 2.3) ждём окончания приёма мастером
    if (!User_WaitFlagTimeout(&i2c_f_masterRx, 2000))
    {
        Error_Handler();
    }
    i2c_f_masterRx = 0;

    // 2.4) ждём окончания передачи слейвом
    if (!User_WaitFlagTimeout(&i2c_f_slaveTx, 2000))
    {
        Error_Handler();
    }
    i2c_f_slaveTx = 0;

    // ----------------- РЕЗУЛЬТАТ -----------------

    // для наглядности — покажем последний принятый байт на светодиодах
    show_byte_on_leds_I2C(i2c_masterRxBuf[I2C_BUF_LEN - 1]);
}

void show_byte_on_leds_I2C(uint8_t value)		//индикация принятых байтов MASTER или SLAVE (в зависимости, кого выберем)
{
    /* Будем использовать младшие 4 бита:
       bit0 -> LD4, bit1 -> LD3, bit2 -> LD5, bit3 -> LD6 */

    HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin,
                      (value & (1 << 0)) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin,
                      (value & (1 << 1)) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin,
                      (value & (1 << 2)) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin,
                      (value & (1 << 3)) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

// Проверка статуса HAL-функций SPI
void I2C_CheckStatus(HAL_StatusTypeDef st)
{
    if (st == HAL_OK)
        return;    // всё хорошо, просто выходим

    if (st == HAL_BUSY)
    {
        // Периферия SPI занята предыдущей операцией
        // Для простоты – зажечь один светодиод и уйти в Error_Handler
        HAL_GPIO_WritePin(LD4_GPIO_Port, LD4_Pin, GPIO_PIN_SET); // LD4 = BUSY
        Error_Handler();
    }
    else if (st == HAL_ERROR)
    {
        // Ошибка конфигурации/аппаратуры SPI
        HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, GPIO_PIN_SET); // LD3 = ERROR
        Error_Handler();
    }
    else
    {
        // Например, HAL_TIMEOUT или что-то ещё
        HAL_GPIO_WritePin(LD6_GPIO_Port, LD6_Pin, GPIO_PIN_SET); // LD6 = OTHER
        Error_Handler();
    }
}
