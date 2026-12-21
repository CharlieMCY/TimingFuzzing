/* Peripherals of the Alientek Pandora (STM32L496VET6) for RIOT. The timer is the
 * first one of RIOT's board nucleo-l496zg, which has the same chip.
 */
#pragma once

/* HSI16 -> PLL (M = 1, N = 20, R = 4) -> 80 MHz for the CPU and both peripheral
 * buses; no crystal is used.
 */
#define CONFIG_CLOCK_PLL_SRC_HSI 1
#define CONFIG_CLOCK_PLL_M 1
#define CONFIG_CLOCK_PLL_N 20
#define CONFIG_CLOCK_PLL_R 4
#define CONFIG_CLOCK_APB1_DIV 1
#define CONFIG_CLOCK_APB2_DIV 1

#include "periph_cpu.h"
#include "clk_conf.h"

#ifdef __cplusplus
extern "C" {
#endif

static const timer_conf_t timer_config[] = {
	{
		.dev = TIM2,
		.max = 0xffffffff,
		.rcc_mask = RCC_APB1ENR1_TIM2EN,
		.bus = APB1,
		.irqn = TIM2_IRQn,
	},
};

#define TIMER_0_ISR isr_tim2

#define TIMER_NUMOF ARRAY_SIZE(timer_config)

#ifdef __cplusplus
}
#endif
