/* The marker and the cycle counter of the STM32L4 (docs/alignment.md). The
 * marker is PB12: it changes its level at the entry and at the return of each
 * call.
 */
#ifndef PROBE_H
#define PROBE_H

#include <stm32l4xx.h>

/* PB12 push-pull output, low, without pull; the cycle counter runs. */
static inline void probe_init(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	GPIOB->BSRR = GPIO_BSRR_BR12;
	GPIOB->OTYPER &= ~GPIO_OTYPER_OT12;
	GPIOB->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED12;
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD12;
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODE12) | GPIO_MODER_MODE12_0;
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static inline uint32_t probe_cycle(void)
{
	return DWT->CYCCNT;
}

/* Masks the interrupts. Returns what probe_unmask() takes to put them back as they were. */
static inline uint32_t probe_mask(void)
{
	uint32_t mask = __get_PRIMASK();

	__disable_irq();
	return mask;
}

static inline void probe_unmask(uint32_t mask)
{
	__set_PRIMASK(mask);
}

/* One edge of the marker between two readings of the cycle counter: three
 * instructions in a row, with interrupts masked. The edge lies between
 * `first` and `second`.
 */
static inline void probe_edge(uint32_t level, uint32_t *first, uint32_t *second)
{
	uint32_t mask = __get_PRIMASK(), before, after;

	__disable_irq();
	__asm volatile("ldr %0, [%4]\n\tstr %2, [%3]\n\tldr %1, [%4]"
		       : "=&r"(before), "=&r"(after)
		       : "r"(level ? GPIO_BSRR_BS12 : GPIO_BSRR_BR12), "r"(&GPIOB->BSRR), "r"(&DWT->CYCCNT)
		       : "memory");
	__set_PRIMASK(mask);
	*first = before;
	*second = after;
}

#endif
