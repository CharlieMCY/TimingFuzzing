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

/* The console of the board, USART1 on PA9 and PA10, for a program that writes to it
 * with the UART driver of RIOT (firmware/minimal). The bench core drives this port
 * itself.
 */
static const uart_conf_t uart_config[] = {
	{
		.dev = USART1,
		.rcc_mask = RCC_APB2ENR_USART1EN,
		.rx_pin = GPIO_PIN(PORT_A, 10),
		.tx_pin = GPIO_PIN(PORT_A, 9),
		.rx_af = GPIO_AF7,
		.tx_af = GPIO_AF7,
		.bus = APB2,
		.irqn = USART1_IRQn,
		.type = STM32_USART,
		.clk_src = 0,
	},
};

#define UART_0_ISR isr_usart1

#define UART_NUMOF ARRAY_SIZE(uart_config)

#ifdef __cplusplus
}
#endif
