/* Board code of the adapter nuttx-oneshot: PB10 is the output of channel 3 of
 * TIM2, pulled down to the level at which its line rests until the channel
 * drives it. The adapter initializes and registers the driver itself, with
 * the count rate of adapter_speed().
 */
#include <nuttx/config.h>

#include <nuttx/board.h>

#include "stm32l4_gpio.h"

void board_late_initialize(void)
{
	stm32_configgpio(GPIO_TIM2_CH3OUT_2 | GPIO_PULLDOWN);
}
