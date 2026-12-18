/*
 * app_jump.c  — Задача 2. Прыжок в чужое приложение.
 */
#include "app_jump.h"

/* Вектор Cortex-M: [0]=MSP, [1]=Reset_Handler. */
#define VECT_MSP_IDX     0u
#define VECT_RESET_IDX   1u

bool AppJump_IsValid(void)
{
    uint32_t msp   = *(volatile uint32_t *)(APP2_BASE_ADDR + 4u * VECT_MSP_IDX);
    uint32_t reset = *(volatile uint32_t *)(APP2_BASE_ADDR + 4u * VECT_RESET_IDX);

    if (msp == 0xFFFFFFFFu || reset == 0xFFFFFFFFu) return false;  /* пусто */
    if ((msp & 0xFFF00000u) != 0x20000000u)         return false;  /* MSP не в SRAM */
    if (reset < APP2_BASE_ADDR || reset >= APP2_END_ADDR) return false;

    return true;
}

void AppJump_ToApp2(void)
{
    typedef void (*pFunction)(void);

    uint32_t jump_address = *(volatile uint32_t *)(APP2_BASE_ADDR + 4u * VECT_RESET_IDX);
    pFunction app_entry   = (pFunction)jump_address;
    uint32_t  app_msp     = *(volatile uint32_t *)(APP2_BASE_ADDR + 4u * VECT_MSP_IDX);

    /* 1) Заглушить SysTick. */
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;

    /* 2) Сброс периферии — ДО запрета прерываний (HAL_DeInit ждёт флаги). */
       HAL_DeInit();

    /* 3) Отключить и очистить ВСЕ NVIC-прерывания. */
    for (uint32_t i = 0; i < 8u; i++) NVIC->ICER[i] = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < 8u; i++) NVIC->ICPR[i] = 0xFFFFFFFFu;

    __disable_irq();
    __DSB();
    __ISB();

    /* 4) Стек App2 + прыжок. */
    __set_MSP(app_msp);
    __DSB();
    __ISB();
    app_entry();

    while (1) { }
}


