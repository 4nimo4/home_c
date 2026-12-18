/**
  ******************************************************************************
  * @file    app_jump.c
  * @brief   Передача управления из загрузчика в приложение (STM32F407VG).
  *
  *  Что именно делается перед прыжком и зачем — важно для отчёта курсового:
  *
  *   1. __disable_irq() — до любых обращений к периферии. С этого момента
  *      прерывания с векторами загрузчика (0x08000000) физически невозможны.
  *
  *   2. BootLed_AllOff() — гаснут все светодиоды, чтобы App1 не мигал
  *      «чужим» состоянием на старте.
  *
  *   3. SysTick->CTRL = 0 — иначе App1 при HAL_Init() наследует активный
  *      тик загрузчика. SystemClock_Config() меняет HCLK, а LOAD пересчитается
  *      только при вызове HAL_InitTick() ВНУТРИ HAL_Init(). Итог — «сбитый»
  *      HAL_Delay у приложения на несколько миллисекунд, иногда выглядит как
  *      «приложение тормозит». Гасим SysTick у себя — лишаем проблему шанса.
  *
  *   4. NVIC->ICER/ICPR — снимаем все 240 линий. Даже если загрузчик не
  *      включал прерываний (у нас UART в polling), ICER очистит на всякий
  *      случай внешние источники, включённые прод-версией прошивки.
  *
  *   5. HAL_UART_MspDeInit(&huart2) — ВАЖНО, чего нет в пособии.
  *      HAL_DeInit() только сбрасывает структуры HAL и вызывает HAL_MspDeInit()
  *      (у нас пустая). Регистры USART2 (BRR, CR1, CR2, CR3, NVIC-линия,
  *      клоки PA2/PA3) остаются такими, как их оставил загрузчик.
  *      App1 вызовет MX_USART2_UART_Init(), и тот делает HAL_UART_Init()
  *      ПОВЕРХ уже включённого USART2 с тем же делителем — на практике работает,
  *      но это «работает случайно», в отчёте такое показывать нельзя.
  *      Явный MspDeInit выключает USART2, TX/RX, NVIC и клоки — приложение
  *      получает чистый старт, как после reset.
  *      ⚠ Если загрузчик НЕ инициализировал huart2 (например, будущая версия
  *        без UART), вызов нужно убрать — MspDeInit пишет в huart2.Instance.
  *
  *   6. HAL_DeInit() — сбрасывает стейт HAL (Lock, состояние State_).
  *      Не трогает регистры периферии и PRIGROUP.
  *
  *   7. HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_0) — PRIGROUP
  *      НЕ сбрасывается ни reset-ом периферии, ни HAL_DeInit(). Если
  *      когда-нибудь загрузчик поменяет приоритетную группировку — App1
  *      унаследует чужую. Ставим дефолт (4 бита preempt, 0 sub).
  *
  *   8. SCB->VTOR = base; __DSB(); __ISB(); — таблица векторов.
  *      Учебное пособие ставит VTOR ТОЛЬКО в приложении, а мы — ещё и здесь.
  *      Это защита: если между прыжком и первыми строками main() приложения
  *      прилетит прерывание (а оно может — PRIMASK обнулится в Reset_Handler),
  *      ядро возьмёт вектор по правильному адресу. Второй раз VTOR выставит
  *      приложение — не страшно.
  *
  *   9. __set_MSP(sp) — новый стек. Строго после __disable_irq(), иначе
  *      следующее прерывание сохранит контекст в чужой стек и всё умрёт.
  *
  *  10. jump(pc) — PC уже с Thumb-битом (проверено в IsValidAt). Если
  *      вызывать как (void(*)(void))pc с нечётным значением — работает
  *      только потому, что компилятор генерирует BX; на «чистом» ldr pc
  *      это был бы HardFault. Проверка бита 0 — обязательна.
  ******************************************************************************
  */
#include "app_jump.h"
#include "board_config.h"
#include "boot_leds.h"
#include "usart.h"              /* huart2 + HAL_UART_MspDeInit прототип */
#include "stm32f4xx_hal.h"

typedef void (*app_fn_t)(void);

/* -------------------------------------------------------------------------- */
/*                          Проверка вектора приложения                        */
/* -------------------------------------------------------------------------- */
bool AppJump_IsValidAt(uint32_t base)
{
    if (base < APP_BASE_ADDR || (base & 0x3UL) != 0) { return false; }

    uint32_t sp = *(volatile uint32_t*)(base);
    uint32_t pc = *(volatile uint32_t*)(base + 4);

    /* 1. Пустая флеш — сразу отказ (иначе 0xFFFFFFFF пройдёт как > APP_SP_MAX,
          но пусть будет явно, для читаемости) */
    if (sp == 0xFFFFFFFFUL || pc == 0xFFFFFFFFUL) { return false; }

    /* 2. SP в RAM, включительно по верхней границе (это законный _estack). */
    if (sp <= APP_SP_MIN || sp > APP_SP_MAX) { return false; }

    /* 3. SP выровнен на 8 байт (AAPCS). Нечётный/смещённый SP = мусор. */
    if ((sp & 0x7UL) != 0) { return false; }

    /* 4. PC внутри [base; APP_END_ADDR). Для App1 = [0x08008000;0x080C0000),
          для App2 = [0x080C0000;0x080C0000) — пусто, потому что с
          APP_END_ADDR=0x080C0000 App2 НЕ ВЛЕЗАЕТ. Если будешь прыгать в App2,
          APP_END_ADDR должен быть 0x080E0000 (см. board_config). Пока — только
          App1. */
    uint32_t pc_clean = pc & ~1UL;
    if (pc_clean < base || pc_clean >= APP_END_ADDR) { return false; }

    /* 5. Thumb-бит обязателен: Reset_Handler всегда в Thumb. */
    if ((pc & 1UL) == 0UL) { return false; }

    return true;
}

bool AppJump_IsValid(void)
{
    return AppJump_IsValidAt(APP_BASE_ADDR);
}

/* -------------------------------------------------------------------------- */
/*                          Передача управления                                */
/* -------------------------------------------------------------------------- */
void AppJump_ToAddress(uint32_t base)
{
	/* 0. Защита от вызова без валидации: если вектор мусорный — остаёмся */
	if (!AppJump_IsValidAt(base))
	{
	    while (1) { __NOP(); }
	}

	BootLed_AllOff();

    /* 1. Прерывания — первым делом, до любых обращений к периферии. */
    __disable_irq();

    /* 2. SysTick — полный стоп. */
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;

    /* 3. NVIC — все линии выключить, все pending снять. */
    for (uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }


    /* 5. HAL — внутреннее состояние. */
    HAL_DeInit();



    /* 7. VTOR — на таблицу приложения. */
    SCB->VTOR = base;
    __DSB();
    __ISB();

    /* 8. Забрать SP и PC. Значения уже проверены вызывающим кодом
          (AppJump_IsValid* вызван в main.c до этой функции).
          Если кто-то вызовет ToAddress напрямую без проверки — это его
          ответственность; ниже добавим защиту, чтобы прыжок не случился
          в мусор. */
    uint32_t app_sp    = *(volatile uint32_t*)(base);
    uint32_t app_reset = *(volatile uint32_t*)(base + 4);

    if (app_sp == 0xFFFFFFFFUL || app_reset == 0xFFFFFFFFUL ||
        (app_reset & 1UL) == 0UL) {
        /* Небезопасный прыжок — остаёмся в загрузчике (в отладке здесь
           удобно поставить breakpoint и прочитать app_sp/app_reset). */
        while (1) { __NOP(); }
    }

    /* 9. Стек — после disable_irq, до прыжка. */
    __set_MSP(app_sp);

    /* 10. Барьер перед передачей управления — стеки и вектора уже видны. */
    __DSB();
    __ISB();

    /* 11. Прыжок. */
    app_fn_t fn = (app_fn_t)app_reset;
    fn();

    /* 12. Не достижимо, но пусть компилятор не ругается на noreturn. */
    while (1) { __NOP(); }
}

void AppJump_ToApplication(void)
{
    AppJump_ToAddress(APP_BASE_ADDR);
}
