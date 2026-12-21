/* Observer board: control serial port and capture pins. */
#include "board.h"

#define BAUD 921600u

#if defined(STM32F767xx)
#define UART_CLOCK 96000000u /* APB2: the PLL divided by 2 */
#define ISR_RXNE USART_ISR_RXNE
#define ISR_TXE USART_ISR_TXE
#elif defined(STM32H743xx)
#define UART_CLOCK 64000000u /* HSI, rcc_pclk2 not divided */
#define ISR_RXNE USART_ISR_RXNE_RXFNE
#define ISR_TXE USART_ISR_TXE_TXFNF
#endif

/* ISR error flags. Their clear bits in ICR sit at the same positions. */
#define RX_ERRORS (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE | USART_ISR_PE)

#define MODE_AF 2u
#define PULL_NONE 0u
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

#if defined(STM32F767xx)
/* Runs the buses from the PLL at 192 MHz, from the 25 MHz crystal of the
 * board: 25 MHz / 25 * 384 / 2. DMA1 takes some bus cycles to store a captured
 * value, and an edge that comes before that is lost. APB1 runs at 48 MHz,
 * which gives its timers 96 MHz, and APB2 at 96 MHz. Above 180 MHz the chip
 * needs the over-drive of its regulator.
 */
static void clock_init(void)
{
	RCC->CFGR &= ~RCC_CFGR_SW; /* the HSI, also when a boot loader has left another clock */
	while ((RCC->CFGR & RCC_CFGR_SWS) != 0u) {
	}
	RCC->CR &= ~RCC_CR_PLLON;
	while ((RCC->CR & RCC_CR_PLLRDY) != 0u) {
	}
	RCC->CR |= RCC_CR_HSEON;
	while ((RCC->CR & RCC_CR_HSERDY) == 0u) {
	}
	RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSE | (25u << RCC_PLLCFGR_PLLM_Pos) | (384u << RCC_PLLCFGR_PLLN_Pos) |
		       (8u << RCC_PLLCFGR_PLLQ_Pos) | (2u << RCC_PLLCFGR_PLLR_Pos); /* P = 2 */
	RCC->CR |= RCC_CR_PLLON;
	RCC->APB1ENR |= RCC_APB1ENR_PWREN;
	(void)RCC->APB1ENR; /* the clock runs before the next access */
	PWR->CR1 |= PWR_CR1_ODEN;
	while ((PWR->CSR1 & PWR_CSR1_ODRDY) == 0u) {
	}
	PWR->CR1 |= PWR_CR1_ODSWEN;
	while ((PWR->CSR1 & PWR_CSR1_ODSWRDY) == 0u) {
	}
	FLASH->ACR = FLASH_ACR_LATENCY_6WS; /* for 180 to 210 MHz at 3.3 V */
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_6WS) {
	}
	while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {
	}
	RCC->CFGR = RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2; /* in place before the faster clock */
	RCC->CFGR |= RCC_CFGR_SW_PLL;
	while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
	}
}
#endif

void board_init(void)
{
#if defined(STM32F767xx)
	clock_init();
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR; /* the clocks run before the next access */
#elif defined(STM32H743xx)
	RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOCEN;
	RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
	(void)RCC->APB2ENR;
#endif

	/* Capture inputs, TIM3 channels 1 to 4 (alternate function 2). */
	for (unsigned pin = 6; pin <= 9; pin++) {
		set_af(GPIOC, pin, 2);
		set2(&GPIOC->MODER, pin, MODE_AF);
	}
	board_pulls(0, 0);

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
	return (GPIOC->IDR >> 6) & 0xFu;
}

void board_pulls(unsigned channels, unsigned high)
{
	for (unsigned i = 0; i < 4u; i++) {
		uint32_t pull = ((channels >> i) & 1u) == 0u ? PULL_NONE : ((high >> i) & 1u) != 0u ? PULL_UP : PULL_DOWN;

		set2(&GPIOC->PUPDR, 6u + i, pull);
	}
}
