/* The program around the core without a framework: ST's start-up code and the
 * clock, 80 MHz from the internal 16 MHz oscillator.
 */
#include <stm32l4xx.h>

#include "control.h"

void __libc_init_array(void) /* ST's start-up code calls it; C needs nothing from it */
{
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

	control_init();
	core_run();
}
