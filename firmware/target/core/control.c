/* Control port: see control.h. */
#include <stm32l4xx.h>

#include "control.h"

#define BAUD 115200u

/* ISR error flags. Their clear bits in ICR sit at the same positions. */
#define RX_ERRORS (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE)

#define MODER_AF 2u
#define PUPDR_UP 1u

static void set2(volatile uint32_t *reg, unsigned pin, uint32_t value)
{
	*reg = (*reg & ~(3u << (2 * pin))) | (value << (2 * pin));
}

static void set_af(GPIO_TypeDef *port, unsigned pin, uint32_t af)
{
	volatile uint32_t *reg = &port->AFR[pin / 8];
	unsigned shift = 4 * (pin % 8);

	*reg = (*reg & ~(0xFu << shift)) | (af << shift);
}

void control_init(uint32_t clock_hz)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR; /* the clocks run before the next access */
	RCC->CCIPR &= ~RCC_CCIPR_USART1SEL; /* kernel clock PCLK2 */

	set_af(GPIOA, 9, 7);
	set_af(GPIOA, 10, 7);
	set2(&GPIOA->PUPDR, 10, PUPDR_UP);
	set2(&GPIOA->MODER, 9, MODER_AF);
	set2(&GPIOA->MODER, 10, MODER_AF);

	USART1->CR1 = 0;
	USART1->CR2 = 0;
	USART1->CR3 = 0;
	USART1->BRR = (clock_hz + BAUD / 2) / BAUD; /* 16x oversampling */
	USART1->ICR = RX_ERRORS;
	USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

unsigned control_rx(uint8_t *byte)
{
	uint32_t isr = USART1->ISR;
	unsigned result = 0;

	if (isr & RX_ERRORS) {
		/* Clear at once: an uncleared overrun would block the next byte. */
		USART1->ICR = isr & RX_ERRORS;
		result |= PROTO_RX_ERROR;
	}
	if (isr & USART_ISR_RXNE) {
		*byte = (uint8_t)USART1->RDR;
		result |= PROTO_RX_BYTE;
	}
	return result;
}

void control_tx(uint8_t byte)
{
	while (!(USART1->ISR & USART_ISR_TXE)) {
	}
	USART1->TDR = byte;
}
