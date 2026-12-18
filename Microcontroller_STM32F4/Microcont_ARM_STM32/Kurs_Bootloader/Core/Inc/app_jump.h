/**
  ******************************************************************************
  * @file    app_jump.h
  * @brief   Передача управления из загрузчика в приложение (STM32F407VG).
  *
  *  Поддерживаются любые валидные точки входа внутри [APP_BASE_ADDR; APP_END_ADDR):
  *  App1 (0x08008000) и App2 (0x080C0000) — параметром base.
  ******************************************************************************
  */
#ifndef APP_JUMP_H
#define APP_JUMP_H

#include <stdbool.h>
#include <stdint.h>

/**
  * @brief Проверить валидность таблицы векторов по адресу base.
  *        Критерии:
  *          - SP  != 0xFFFFFFFF и лежит в [APP_SP_MIN; APP_SP_MAX] (вкл.),
  *          - SP  выровнен на 8 байт (AAPCS),
  *          - PC  != 0xFFFFFFFF и лежит в [base; APP_END_ADDR),
  *          - PC  имеет Thumb-бит (бит 0 = 1), иначе HardFault при вызове.
  * @retval true  — можно прыгать.
  */
bool AppJump_IsValidAt(uint32_t base);

/**
  * @brief Проверка для приложения по умолчанию (APP_BASE_ADDR).
  */
bool AppJump_IsValid(void);

/**
  * @brief Передать управление по адресу base. Не возвращается.
  *        Последовательность:
  *           __disable_irq();
  *           BootLed_AllOff();
  *           SysTick off;
  *           NVIC->ICER/ICPR clear;
  *           HAL_UART_MspDeInit(&huart2);   ← только если загрузчик его открывал
  *           HAL_DeInit();
  *           HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_0);
  *           SCB->VTOR = base;  __DSB(); __ISB();
  *           __set_MSP(sp);
  *           jump(pc);
  * @param base  Базовый адрес приложения (0x08008000, 0x080C0000 …).
  * @note  Если base невалиден — функция не прыгает и уходит в while(1).
  */
void AppJump_ToAddress(uint32_t base) __attribute__((noreturn));

/**
  * @brief Обёртка для App1 (APP_BASE_ADDR). Совместимость с текущим main.c:
  *        `AppJump_ToApplication()` в вызовах не правится.
  */
void AppJump_ToApplication(void) __attribute__((noreturn));

#endif /* APP_JUMP_H */
