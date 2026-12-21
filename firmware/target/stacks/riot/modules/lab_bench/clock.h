/* The bench core takes the clock rate from ST's variable. RIOT has no use for
 * it and keeps ST's header with these declarations, system_stm32l4xx.h, out of
 * its build (cpu/stm32/Makefile.include).
 */
#pragma once

#include <stdint.h>

extern uint32_t SystemCoreClock;
void SystemCoreClockUpdate(void);
