/* Marker pin PB12: it changes its level at the entry of each test call and at
 * its return. Each edge is one register write, and the cycle counter is read in
 * the instruction next to it.
 */
#ifndef PROBE_H
#define PROBE_H

#include <stm32l4xx.h>

static inline uint32_t marker_level(uint32_t level)
{
	return level ? GPIO_BSRR_BS12 : GPIO_BSRR_BR12;
}

static inline void marker_set(uint32_t level)
{
	GPIOB->BSRR = marker_level(level);
}

/* At an entry: the edge, then the time. */
static inline uint32_t marker_in(uint32_t level)
{
	uint32_t cycle;

	__asm volatile("str %1, [%2]\n\tldr %0, [%3]" : "=&r"(cycle)
		       : "r"(marker_level(level)), "r"(&GPIOB->BSRR), "r"(&DWT->CYCCNT) : "memory");
	return cycle;
}

/* At a return: the time, then the edge. */
static inline uint32_t marker_out(uint32_t level)
{
	uint32_t cycle;

	__asm volatile("ldr %0, [%3]\n\tstr %1, [%2]" : "=&r"(cycle)
		       : "r"(marker_level(level)), "r"(&GPIOB->BSRR), "r"(&DWT->CYCCNT) : "memory");
	return cycle;
}

/* PB12 push-pull output, low, without pull. */
static inline void marker_init(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	marker_set(0);
	GPIOB->OTYPER &= ~GPIO_OTYPER_OT12;
	GPIOB->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED12;
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD12;
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODE12) | GPIO_MODER_MODE12_0;
}

#endif
