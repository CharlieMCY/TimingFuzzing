/* Board code of NuttX for the adapter nuttx-oneshot. It registers the oneshot
 * driver of TIM2 as /dev/oneshot0, with a resolution of 1 microsecond, and
 * makes PB10 the output of channel 3 of TIM2: PWM mode 2 with the compare
 * value 1, so the line is high while the counter is not 0.
 */
#include <nuttx/config.h>

#include <nuttx/board.h>
#include <nuttx/timers/oneshot.h>

#include "arm_internal.h"
#include "stm32/stm32_tim.h"
#include "stm32l4_gpio.h"

#define TIM2_CH3_PB10	(GPIO_ALT | GPIO_AF1 | GPIO_PUSHPULL | GPIO_FLOAT | \
			 GPIO_PORTB | GPIO_PIN10)

void board_late_initialize(void)
{
	struct oneshot_lowerhalf_s *lower;

	lower = oneshot_initialize(2, 1);
	if (!lower)
		return;

	modifyreg32(STM32_TIM2_CCMR2,
		    GTIM_CCMR2_CC3S_MASK | GTIM_CCMR2_OC3PE |
		    GTIM_CCMR2_OC3M_MASK,
		    GTIM_CCMR_MODE_PWM2 << GTIM_CCMR2_OC3M_SHIFT);
	putreg32(1, STM32_TIM2_CCR3);
	modifyreg32(STM32_TIM2_CCER, GTIM_CCER_CC3P, GTIM_CCER_CC3E);
	stm32_configgpio(TIM2_CH3_PB10);

	oneshot_register("/dev/oneshot0", lower);
}
