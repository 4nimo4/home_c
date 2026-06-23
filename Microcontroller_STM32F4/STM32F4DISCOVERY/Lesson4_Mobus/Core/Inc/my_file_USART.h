#ifndef INC_MY_FILE_USART_H_
#define INC_MY_FILE_USART_H_

#include "main.h"

void USART_Init(void);

// Обработчик принятой команды (строки из UART)
void USART_CommandHandler(uint8_t *buf, uint16_t size);

// Главная задача USART (вызывать в while(1))
void USART_Task(void);

// запуск приёма по UART2 (консоль)
void USART2_ConsoleStart(void);


#endif /* INC_MY_FILE_USART_H_ */
