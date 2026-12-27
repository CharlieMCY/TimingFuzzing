/* Board code of NuttX for the minimal program of the timer driver. It registers TIM2 as
 * /dev/timer0, which is what the boards of NuttX do with stm32_timer_initialize().
 */
#include <nuttx/config.h>

#include <nuttx/board.h>

#include "stm32/stm32_tim.h"

void board_late_initialize(void)
{
	stm32_timer_initialize("/dev/timer0", 2);
}
