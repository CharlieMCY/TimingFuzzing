/* Board file of NuttX for the Alientek Pandora with an STM32L496VET6: no
 * crystal is used, and NuttX sets no pin of its own. An adapter sets the pins
 * of its driver; the bench core sets its own.
 *
 * NuttX reads the clock tree from here (arch/arm/src/stm32l4/stm32l4x6xx_rcc.c).
 */
#ifndef __ARCH_BOARD_BOARD_H
#define __ARCH_BOARD_BOARD_H

#include <nuttx/config.h>

/* HSI16 -> PLL (M = 1, N = 20, R = 4) -> SYSCLK = 16 MHz / 1 * 20 / 4 = 80 MHz */

#define STM32_HSI_FREQUENCY     16000000ul
#define STM32_LSI_FREQUENCY     32000
#define STM32_LSE_FREQUENCY     32768

#define STM32_BOARD_USEHSI

#define STM32_PLLCFG_PLLM       RCC_PLLCFG_PLLM(1)
#define STM32_PLLCFG_PLLN       RCC_PLLCFG_PLLN(20)
#define STM32_PLLCFG_PLLP       0
#undef  STM32_PLLCFG_PLLP_ENABLED
#define STM32_PLLCFG_PLLQ       RCC_PLLCFG_PLLQ_2
#undef  STM32_PLLCFG_PLLQ_ENABLED
#define STM32_PLLCFG_PLLR       RCC_PLLCFG_PLLR_4
#define STM32_PLLCFG_PLLR_ENABLED

#define STM32_SYSCLK_FREQUENCY  80000000ul

/* HCLK = PCLK1 = PCLK2 = SYSCLK */

#define STM32_RCC_CFGR_HPRE     RCC_CFGR_HPRE_SYSCLK
#define STM32_HCLK_FREQUENCY    STM32_SYSCLK_FREQUENCY
#define STM32_RCC_CFGR_PPRE1    RCC_CFGR_PPRE1_HCLK
#define STM32_PCLK1_FREQUENCY   STM32_HCLK_FREQUENCY
#define STM32_RCC_CFGR_PPRE2    RCC_CFGR_PPRE2_HCLK
#define STM32_PCLK2_FREQUENCY   STM32_HCLK_FREQUENCY

/* The timers run from their bus clock: no bus clock is divided. */

#define STM32_TIM1_CLKIN        STM32_PCLK2_FREQUENCY
#define STM32_TIM2_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM3_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM4_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM5_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM6_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM7_CLKIN        STM32_PCLK1_FREQUENCY
#define STM32_TIM8_CLKIN        STM32_PCLK2_FREQUENCY
#define STM32_TIM15_CLKIN       STM32_PCLK2_FREQUENCY
#define STM32_TIM16_CLKIN       STM32_PCLK2_FREQUENCY
#define STM32_TIM17_CLKIN       STM32_PCLK2_FREQUENCY
#define STM32_LPTIM1_CLKIN      STM32_PCLK1_FREQUENCY
#define STM32_LPTIM2_CLKIN      STM32_PCLK1_FREQUENCY

/* The console of a program that has one: USART1 on PA9 and PA10. */

#define GPIO_USART1_TX           GPIO_USART1_TX_1
#define GPIO_USART1_RX           GPIO_USART1_RX_1

#endif /* __ARCH_BOARD_BOARD_H */
