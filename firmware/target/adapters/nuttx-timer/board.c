/* Board code of NuttX for the timer driver: it registers the lower half of
 * TIM2 as /dev/timer0.
 */
#include <nuttx/config.h>

#include <nuttx/board.h>

#include "stm32/stm32_tim.h"

void board_late_initialize(void)
{
	stm32_timer_initialize("/dev/timer0", 2);
}
