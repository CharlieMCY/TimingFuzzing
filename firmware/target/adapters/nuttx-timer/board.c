/* Board code of NuttX for the adapter nuttx-timer: it registers TIM2 as the
 * timer device /dev/timer0.
 */
#include <nuttx/config.h>

#include <nuttx/board.h>

#include "stm32/stm32_tim.h"

void board_late_initialize(void)
{
	stm32_timer_initialize("/dev/timer0", 2);
}
