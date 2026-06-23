/*
 * my_file_SPI.c
 *
 *  Created on: May 27, 2026
 *      Author: mikhail
 *
 *  //-----------------------------------------------------------------------------------------------------
	//КЛАССИЧЕСКИЙ СТАНДАРТ SPI
	//-----------------------------------------------------------------------------------------------------
  	// Активируем NSS (обычно низкий уровень для выбора слейва)
	//HAL_GPIO_WritePin(SPI2_NSS_GPIO_Port, SPI2_NSS_Pin, GPIO_PIN_RESET);//классически SPI требует, чтобы,  сначала опустили защелку, а потом передали данные
	//по стандарту 595 он сначала принимает данные, а потом ждет пока опустят защелку
	// Обмен по SPI2
	//HAL_SPI_TransmitReceive(&hspi2, &TxData, &RxData, sizeof(TxData), 1); // передача и прием данных, в данном случае передаем и принимаем один байт
		  	  	  	  	  	//обязательно нужно следить за тем, чтобы размер передаваемых данных и размер принимаемых данных совпадали
	// Деактивируем NSS
	//HAL_GPIO_WritePin(SPI2_NSS_GPIO_Port, SPI2_NSS_Pin, GPIO_PIN_SET);// после получения данных подняли защелку
	//HAL_Delay(100);//задержка необходима, чтобы не было проблем при работе интиерфейса, могут не успевать переключаться различные линии
  	  	  	 //она может быть и меньше 100мс

	//-----------------------------------------------------------------------------------------------------
	//595 СТАНДАРТ SPI
	//-----------------------------------------------------------------------------------------------------
	// Активируем NSS (обычно низкий уровень для выбора слейва)

	// Обмен по SPI2
	//HAL_SPI_TransmitReceive(&hspi2, &TxData, &RxData, sizeof(TxData), 1); // передача и прием данных, в данном случае передаем и принимаем один байт
		  //обязательно нужно следить за тем, чтобы размер передаваемых данных и размер принимаемых данных совпадали

	//HAL_GPIO_WritePin(SPI2_NSS_GPIO_Port, SPI2_NSS_Pin, GPIO_PIN_RESET); //по стандарту 595 он сначала принимает данные, а потом ждет пока опустят защелку

	//HAL_Delay(1); //делаем небольшую задержку, но это скорее всего будет для стандарта 595
	// Деактивируем NSS
	//HAL_GPIO_WritePin(SPI2_NSS_GPIO_Port, SPI2_NSS_Pin, GPIO_PIN_SET);// после получения данных подняли защелку
	//HAL_Delay(100);//задержка необходима, чтобы не было проблем при работе интиерфейса, могут не успевать переключаться различные линии
			  	  	 //она может быть и меньше 100мс
	//-----------------------------------------------------------------------------------------------------
	 *
	//-----------------------------------------------------------------------------------------------------
	//ЗАДАНИЕ И СХЕМА ПОДКЛЮЧЕНИЯ SPI
	//-----------------------------------------------------------------------------------------------------
	 * Необходимо на одном микроконтроллере настроить master SPI и slave SPI и передать и принять
	 * 1. Один байт
	 * 2. Массив байт
	 * 3. Массив байт,с использованием DMA
	 *
	 * Сондинения схемы (SPI1 – master, SPI2 – slave) такие:
	 *
	 *На самой STM32F4DISCOVERY специальных «перемычек» для связи SPI1↔SPI2 нет, всё делается проводками между контактами разъёмов

		Функция			Master (SPI1)				Slave (SPI2)				Как соединить на плате
		-------			-------------				------------				----------------------
		SCK				PA5 (SPI1_SCK)				PB13 (SPI2_SCK)				провод PA5 → PB13
		MOSI			PA7 (SPI1_MOSI)				PB15 (SPI2_MOSI)			провод PA7 → PB15
		MISO			PA6 (SPI1_MISO)				PC2 (SPI2_MISO)				провод PA6 → PC2
		NSS/CS			PA2 (SPI1_CS_MASTER, GPIO)	PB12 (SPI2_NSS, AF5)		провод PA2 → PB12
	 *
	//-----------------------------------------------------------------------------------------------------
 */
#include "my_file_SPI.h"

uint8_t masterTx = 0xA5;   // мастер отправляет 0b1010 0101
uint8_t masterRx = 0x00;   // сюда мастер примет байт от слейва

uint8_t slaveTx = 0x3C;    // слейв будет отправлять 0b0011 1100
uint8_t slaveRx = 0x00;    // сюда слейв примет байт от мастера

volatile uint8_t spi2_done = 0; //флаг прерывания , по окончанию приема данных slave
volatile uint8_t spi2_dma_done = 0;  // флаг окончания обмена по DMA (slave)

// Массивы
#define SPI_BUF_LEN  8		//длина массива

uint8_t masterTxBuf[SPI_BUF_LEN] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
uint8_t masterRxBuf[SPI_BUF_LEN] = {0};

uint8_t slaveTxBuf[SPI_BUF_LEN]  = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xF0, 0x0F, 0x55};
uint8_t slaveRxBuf[SPI_BUF_LEN]  = {0};

void User_SPI_Init(void)
{
//инициализируем вывод SPI1_CS_MASTER в 1, чтобы грантированно при старте системы он был в высоком (неактивном) состоянии
	HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_SET);
}

//Колбэк слейва:
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance == SPI2)
    {
        spi2_done = 1;   // слейв закончил приём/передачу
        spi2_dma_done = 1;   // флаг для DMA
    }
}

void User_SPI_1_Bite_Master_Slave(void)	//Предача-прием одного байта
{
	 	 spi2_done = 0;

	    // 1) Запускаем слейв на обмен (через прерывание)
	    HAL_StatusTypeDef st; // переменная для хранения статуса выполнения функции HAL (HAL_OK, HAL_ERROR, HAL_BUSY и т.п.)
	    st = HAL_SPI_TransmitReceive_IT(&hspi2, &slaveTx, &slaveRx, 1);
	    SPI_CheckStatus(st);  // здесь обработаем HAL_BUSY / HAL_ERROR и т.п.

	    // 2) Активируем NSS у слейва (через GPIO мастера)
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_RESET);

	    // 3) Мастер передаёт и принимает байт (блокирующий вызов)
	    HAL_SPI_TransmitReceive(&hspi1, &masterTx, &masterRx, 1, 100);
	    SPI_CheckStatus(st);  // здесь обработаем HAL_BUSY / HAL_ERROR и т.п.

	    // 4) Деактивируем NSS
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_SET);

	    // 5) Ждём завершения приёма на слейве
	    while (!spi2_done)
	    {
	        // можно добавить таймаут
	    }

	    // 6) Показать на светодиодах, что принял, например, мастер
	    show_byte_on_leds(masterRx);

	    // здесь удобно смотреть в отладчике:
	    // masterTx, masterRx, slaveTx, slaveRx
}

void User_SPI_Massiv_Bite_Master_Slave(void)	//Предача-прием массива байт
{
	HAL_StatusTypeDef st;

	    spi2_done = 0;

	    // 1) Запускаем SLAVE (SPI2) на обмен массива в прерывании
	    st = HAL_SPI_TransmitReceive_IT(&hspi2,
	                                    slaveTxBuf,   // что шлёт слейв
	                                    slaveRxBuf,   // что принимает слейв
	                                    SPI_BUF_LEN); // сколько байт
	    SPI_CheckStatus(st);

	    // 2) Активируем CS мастера
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_RESET);

	    // 3) MASTER (SPI1) передаёт и принимает массив (блокирующий вызов)
	    st = HAL_SPI_TransmitReceive(&hspi1,
	                                 masterTxBuf,   // что шлёт мастер
	                                 masterRxBuf,   // что принимает мастер
	                                 SPI_BUF_LEN,
	                                 1000);         // таймаут побольше, чем для 1 байта
	    SPI_CheckStatus(st);

	    // 4) Деактивируем CS
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_SET);

	    // 5) Ждём окончания обмена на SLAVE (флаг поднимет колбэк)
	    while (!spi2_done)
	    {
	        // при желании можно добавить таймаут
	    }

	    // 6) Для примера: показать младшие 4 бита последнего принятого байта мастера
	    show_byte_on_leds(masterRxBuf[SPI_BUF_LEN - 1]);

	    // здесь удобно смотреть в отладчике содержимое:
	    // masterTxBuf[], masterRxBuf[], slaveTxBuf[], slaveRxBuf[]
}

void User_SPI_Massiv_Bite_Master_Slave_DMA(void) //Предача-прием массива байт через DMA
{
	 HAL_StatusTypeDef st;

	    spi2_dma_done = 0;

	    // 1) Запускаем SLAVE (SPI2) на обмен массива по DMA
	    st = HAL_SPI_TransmitReceive_DMA(&hspi2,
	                                     slaveTxBuf,   // что шлёт слейв
	                                     slaveRxBuf,   // что принимает слейв
	                                     SPI_BUF_LEN);
	    SPI_CheckStatus(st);

	    // 2) Активируем CS мастера
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_RESET);

	    // 3) MASTER (SPI1) – обмен по DMA
	    st = HAL_SPI_TransmitReceive_DMA(&hspi1,
	                                     masterTxBuf,  // что шлёт мастер
	                                     masterRxBuf,  // что принимает мастер
	                                     SPI_BUF_LEN);
	    SPI_CheckStatus(st);

	    // 4) Ждём окончания обмена на SLAVE (флаг поднимет DMA‑колбэк)
	    while (!spi2_dma_done)
	    {
	        // по-хорошему добавить таймаут
	    }

	    // 5) Деактивируем CS
	    HAL_GPIO_WritePin(SPI1_CS_MASTER_GPIO_Port, SPI1_CS_MASTER_Pin, GPIO_PIN_SET);

	    // 6) Покажем младшие 4 бита последнего принятого байта мастера
	    show_byte_on_leds(masterRxBuf[SPI_BUF_LEN - 1]);

	    // Здесь в отладчике смотрим masterTxBuf, masterRxBuf, slaveTxBuf, slaveRxBuf
}

void show_byte_on_leds(uint8_t value)		//индикация принятых байтов MASTER или SLAVE (в зависимости, кого выберем)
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
void SPI_CheckStatus(HAL_StatusTypeDef st)
{
    if (st == HAL_OK)
        return;    // всё хорошо, просто выходим

    if (st == HAL_BUSY)
    {
        // Периферия SPI занята предыдущей операцией
        // Для простоты – зажечь один светодиод и уйти в Error_Handler
        HAL_GPIO_WritePin(LD5_GPIO_Port, LD5_Pin, GPIO_PIN_SET); // LD5 = BUSY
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
