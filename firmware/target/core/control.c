/* The control port: USART1 at 921600 baud, 8 data bits, no parity, on PA9 (TX)
 * and PA10 (RX), driven by its registers. It uses no driver, so it is the same
 * with every framework.
 */
#include <stm32l4xx.h>

#include "control.h"
#include "proto.h"

#define BAUD 921600u
#define RX_ERRORS (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)

void control_init(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR;                 /* the clocks run before the next access */
	RCC->CCIPR &= ~RCC_CCIPR_USART1SEL; /* the clock of USART1 is that of its bus */

	GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xffu << 4)) | (0x77u << 4); /* PA9, PA10: USART1 */
	GPIOA->PUPDR = (GPIOA->PUPDR & ~GPIO_PUPDR_PUPD10) | GPIO_PUPDR_PUPD10_0;
	GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODE9 | GPIO_MODER_MODE10)) | GPIO_MODER_MODE9_1 |
		       GPIO_MODER_MODE10_1;
	USART1->CR1 = 0;
	USART1->CR2 = 0;
	USART1->CR3 = 0;
	USART1->BRR = (CORE_HZ + BAUD / 2u) / BAUD;
	USART1->ICR = RX_ERRORS;
	USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

unsigned control_rx(uint8_t *byte)
{
	uint32_t isr = USART1->ISR;
	unsigned result = 0;

	if (isr & RX_ERRORS) {
		USART1->ICR = isr & RX_ERRORS; /* an overrun that is not cleared blocks the next byte */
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
