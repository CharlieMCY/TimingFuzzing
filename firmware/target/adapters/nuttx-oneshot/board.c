/* Board code of NuttX for the one-shot timer, as the board code of any NuttX
 * board does it for its drivers: it registers TIM2 as /dev/oneshot0 with a
 * resolution of 1 us and sets the pin.
 *
 * The pin is the output of the third channel of TIM2 on PB10. It is high while
 * the counter is above zero, so the observer sees when the hardware has a
 * request to come: the driver counts up from zero for each request and sets
 * the counter back to zero at a stop, and the hardware does so at the end. The
 * driver never touches the output settings of the timer.
 */
#include <nuttx/config.h>

#include <nuttx/board.h>
#include <nuttx/timers/oneshot.h>

#include "arm_internal.h"
#include "stm32l4_gpio.h"
#include "hardware/stm32l4_tim.h"

/* NuttX calls this after its own initialization, just before it starts the
 * bench core (CONFIG_BOARD_LATE_INITIALIZE). A device that is missing shows
 * when the adapter opens it.
 */
void board_late_initialize(void)
{
	struct oneshot_lowerhalf_s *oneshot = oneshot_initialize(2, 1);

	if (oneshot == NULL || oneshot_register("/dev/oneshot0", oneshot) < 0) {
		return;
	}
	/* PWM mode 2 with the compare value 1: high from the counter value 1 on. */
	putreg32(1, STM32_TIM2_CCR3);
	modifyreg32(STM32_TIM2_CCMR2, GTIM_CCMR2_CC3S_MASK | GTIM_CCMR2_OC3M_MASK,
		    GTIM_CCMR_MODE_PWM2 << GTIM_CCMR2_OC3M_SHIFT);
	modifyreg32(STM32_TIM2_CCER, 0, GTIM_CCER_CC3E);
	stm32_configgpio(GPIO_TIM2_CH3OUT_2 | GPIO_SPEED_50MHz);
}
