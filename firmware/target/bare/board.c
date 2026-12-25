/* The program around the core without a framework: ST's start-up code, the
 * clock and the control port. The clock is 80 MHz from the internal 16 MHz
 * oscillator; the control port is USART1 on PA9 and PA10 at 921600 baud.
 */
#include <stm32l4xx.h>

#include "board.h"
#include "proto.h"

#define BAUD 921600u
#define RX_ERRORS (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)

void __libc_init_array(void) /* ST's start-up code calls it; C needs nothing from it */
{
}

unsigned board_rx(uint8_t *byte)
{
	uint32_t isr = USART1->ISR;
	unsigned result = 0;

	if (isr & RX_ERRORS) {
		USART1->ICR = isr & RX_ERRORS;
		result |= PROTO_RX_ERROR;
	}
	if (isr & USART_ISR_RXNE) {
		*byte = (uint8_t)USART1->RDR;
		result |= PROTO_RX_BYTE;
	}
	return result;
}

void board_tx(uint8_t byte)
{
	while (!(USART1->ISR & USART_ISR_TXE)) {
	}
	USART1->TDR = byte;
}

int main(void)
{
	RCC->CR |= RCC_CR_HSION;
	while (!(RCC->CR & RCC_CR_HSIRDY)) {
	}
	FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4WS;
	RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | (20u << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLR_0 |
		       RCC_PLLCFGR_PLLREN; /* 16 MHz * 20 / 4 */
	RCC->CR |= RCC_CR_PLLON;
	while (!(RCC->CR & RCC_CR_PLLRDY)) {
	}
	RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
	while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
	}

	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR;
	GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xffu << 4)) | (0x77u << 4); /* PA9, PA10: USART1 */
	GPIOA->MODER = (GPIOA->MODER & ~(GPIO_MODER_MODE9 | GPIO_MODER_MODE10)) | GPIO_MODER_MODE9_1 |
		       GPIO_MODER_MODE10_1;
	USART1->BRR = (BOARD_CPU_HZ + BAUD / 2u) / BAUD;
	USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

	core_run();
}
