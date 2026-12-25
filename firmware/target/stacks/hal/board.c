/* The program around the core for a driver of ST's HAL: ST's start-up code,
 * the HAL, and the clock, 80 MHz from the internal 16 MHz oscillator.
 */
#include "stm32l4xx_hal.h"

#include "control.h"

void SysTick_Handler(void)
{
	HAL_IncTick();
}

void __libc_init_array(void) /* ST's start-up code calls it; C needs nothing from it */
{
}

int main(void)
{
	RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_HSI, .HSIState = RCC_HSI_ON,
				   .HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT,
				   .PLL = { .PLLState = RCC_PLL_ON, .PLLSource = RCC_PLLSOURCE_HSI,
					    .PLLM = 1, .PLLN = 10, .PLLR = 2, .PLLP = 7, .PLLQ = 4 } };
	RCC_ClkInitTypeDef clk = { .ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
						RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
				   .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK,
				   .AHBCLKDivider = RCC_SYSCLK_DIV1, .APB1CLKDivider = RCC_HCLK_DIV1,
				   .APB2CLKDivider = RCC_HCLK_DIV1 };

	HAL_Init();
	HAL_RCC_OscConfig(&osc);
	HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
	HAL_InitTick(0); /* the tick of the HAL also runs inside the callbacks of the drivers */
	control_init();
	core_run();
}
