/* What the bench core expects around it, from ST's HAL below the CMSIS-Driver.
 * As in a program that STM32CubeMX generates, main() starts the HAL, sets the
 * clock and calls the start-up code of the peripheral (cfg/<driver>/mx.c). Then
 * it calls the main() of the bench core, which is compiled as bench_main.
 */
#include "stm32l4xx_hal.h"

int bench_main(void);
void mx_init(void);

/* ST's start-up code calls it; C needs nothing from it. */
void __libc_init_array(void)
{
}

/* The HAL measures its time-outs with HAL_GetTick. HAL_InitTick and HAL_GetTick
 * are weak in the HAL, to be replaced by the user. Here SysTick counts periods
 * of 1 ms without an interrupt, and HAL_GetTick counts one period when it finds
 * that one has ended. In a loop that waits, the time is right; a time-out can
 * be late, never early. Nothing runs in the background.
 */
HAL_StatusTypeDef HAL_InitTick(uint32_t priority)
{
	(void)priority;
	SysTick->LOAD = SystemCoreClock / 1000u - 1u;
	SysTick->VAL = 0;
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
	return HAL_OK;
}

uint32_t HAL_GetTick(void)
{
	if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) { /* reading clears the flag */
		uwTick++;
	}
	return uwTick;
}

/* The HAL calls it from HAL_Init. */
void HAL_MspInit(void)
{
	__HAL_RCC_SYSCFG_CLK_ENABLE();
	__HAL_RCC_PWR_CLK_ENABLE();
}

/* HSI16 -> PLL (M = 1, N = 20, R = 4) -> 80 MHz for the CPU and both peripheral
 * buses. If a step fails, the clock stays as it is: the bench core reports the
 * frequency that it finds, and the host checks it.
 */
static void clock(void)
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

	if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) == HAL_OK &&
	    HAL_RCC_OscConfig(&osc) == HAL_OK) {
		(void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
	}
}

int main(void)
{
	HAL_Init();
	clock();
	mx_init();
	return bench_main();
}
