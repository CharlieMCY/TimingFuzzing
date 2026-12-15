/* Marker pin PB12: high during each test call. Each edge is one register
 * write.
 */
#ifndef PROBE_H
#define PROBE_H

#include <stm32l4xx.h>

static inline void marker_high(void)
{
	GPIOB->BSRR = GPIO_BSRR_BS12;
}

static inline void marker_low(void)
{
	GPIOB->BSRR = GPIO_BSRR_BR12;
}

/* PB12 push-pull output, low, without pull. */
static inline void marker_init(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	marker_low();
	GPIOB->OTYPER &= ~GPIO_OTYPER_OT12;
	GPIOB->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED12;
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD12;
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODE12) | GPIO_MODER_MODE12_0;
}

#endif
