/* Observer board: control serial port and capture pins. */
#include "board.h"

#define BAUD 115200u

#if defined(STM32F767xx)
#define UART_CLOCK 16000000u /* HSI, APB2 not divided */
#define ISR_RXNE USART_ISR_RXNE
#define ISR_TXE USART_ISR_TXE
#elif defined(STM32H743xx)
#define UART_CLOCK 64000000u /* HSI, rcc_pclk2 not divided */
#define ISR_RXNE USART_ISR_RXNE_RXFNE
#define ISR_TXE USART_ISR_TXE_TXFNF
#endif

/* ISR error flags. Their clear bits in ICR sit at the same positions. */
#define RX_ERRORS (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE)

#define MODE_INPUT 0u
#define MODE_AF 2u
#define PULL_UP 1u
#define PULL_DOWN 2u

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

void board_init(void)
{
#if defined(STM32F767xx)
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR; /* the clocks run before the next access */
#elif defined(STM32H743xx)
	RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOCEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR;
#endif

	/* Capture inputs: channel 1 idles high, channel 2 idles low. */
	set2(&GPIOC->PUPDR, 6, PULL_UP);
	set2(&GPIOC->PUPDR, 7, PULL_DOWN);
	set2(&GPIOC->MODER, 6, MODE_INPUT);
	set2(&GPIOC->MODER, 7, MODE_INPUT);

	/* USART1: PA9 TX, PA10 RX with pull-up, alternate function 7. */
	set_af(GPIOA, 9, 7);
	set_af(GPIOA, 10, 7);
	set2(&GPIOA->PUPDR, 10, PULL_UP);
	set2(&GPIOA->MODER, 9, MODE_AF);
	set2(&GPIOA->MODER, 10, MODE_AF);

	USART1->CR1 = 0;
	USART1->CR2 = 0;
	USART1->CR3 = 0;
	USART1->BRR = (UART_CLOCK + BAUD / 2) / BAUD; /* 16x oversampling */
	USART1->ICR = RX_ERRORS;
	USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

unsigned board_rx(uint8_t *byte)
{
	uint32_t isr = USART1->ISR;
	unsigned result = 0;

	if (isr & RX_ERRORS) {
		/* Clear at once: an uncleared overrun would block the next byte. */
		USART1->ICR = isr & RX_ERRORS;
		result |= PROTO_RX_ERROR;
	}
	if (isr & ISR_RXNE) {
		*byte = (uint8_t)USART1->RDR;
		result |= PROTO_RX_BYTE;
	}
	return result;
}

void board_tx(uint8_t byte)
{
	while (!(USART1->ISR & ISR_TXE)) {
	}
	USART1->TDR = byte;
}

unsigned board_pins(void)
{
	uint32_t idr = GPIOC->IDR;

	return ((idr >> 6) & 1u) | (((idr >> 7) & 1u) << 1);
}
