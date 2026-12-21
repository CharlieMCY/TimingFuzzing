/* Clock of the board: no crystal is used. HSI16 -> PLL (M = 1, N = 20, R = 4)
 * -> SYSCLK = HCLK = PCLK1 = PCLK2 = 80 MHz. Mbed OS calls SetSysClock when it
 * starts. Its own function for this chip is weak, to be replaced by a board; it
 * makes the same 80 MHz from the same oscillator with M = 2 and R = 2.
 */
#include "cmsis.h"
#include "mbed_error.h"

void SetSysClock(void)
{
	RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_HSI, .HSIState = RCC_HSI_ON,
				   .HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT,
				   .PLL = { .PLLState = RCC_PLL_ON, .PLLSource = RCC_PLLSOURCE_HSI, .PLLM = 1,
					    .PLLN = 20, .PLLP = RCC_PLLP_DIV7, .PLLQ = RCC_PLLQ_DIV2,
					    .PLLR = RCC_PLLR_DIV4 } };
	RCC_ClkInitTypeDef clk = { .ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
						RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
				   .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK, .AHBCLKDivider = RCC_SYSCLK_DIV1,
				   .APB1CLKDivider = RCC_HCLK_DIV1, .APB2CLKDivider = RCC_HCLK_DIV1 };

	if (HAL_RCC_OscConfig(&osc) != HAL_OK || HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK) {
		error("SetSysClock failed\n");
	}
}
