/* Zephyr build of the target firmware: runs the bench core in the main thread. */
#include <zephyr/kernel.h>
#include <zephyr/drivers/clock_control/stm32_clock_control.h>

#include "bench.h"

/* CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC is SYSCLK. */
#define HCLK_HZ (CONFIG_SYS_CLOCK_HW_CYCLES_PER_SEC / STM32_AHB_PRESCALER)

int main(void)
{
	static const struct bench_config config = {
		.build = LAB_BUILD,
		.cpu_hz = HCLK_HZ,
		.control_clock_hz = HCLK_HZ / STM32_APB2_PRESCALER,
	};

	bench_main(&config);
	return 0;
}
