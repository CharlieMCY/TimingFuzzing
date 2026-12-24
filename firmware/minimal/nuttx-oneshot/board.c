/* Board code of NuttX for the minimal program of the oneshot timer. It registers TIM2 as
 * /dev/oneshot2 with a resolution of 1 us, which is what the common code of the STM32
 * boards of NuttX does with CONFIG_BOARD_STM32_COMMON_TIM2_ONESHOT
 * (boards/arm/common/stm32/src/board_timer.c).
 */
#include <nuttx/config.h>

#include <nuttx/board.h>
#include <nuttx/timers/oneshot.h>

void board_late_initialize(void)
{
	struct oneshot_lowerhalf_s *oneshot = oneshot_initialize(2, 1);

	if (oneshot != NULL) {
		oneshot_register("/dev/oneshot2", oneshot);
	}
}
