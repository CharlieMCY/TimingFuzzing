/* What the bench core expects around it, from ChibiOS: the HAL is started
 * before main(). ChibiOS sets the clock and keeps SystemCoreClock itself.
 */
#include "hal.h"

void SystemCoreClockUpdate(void)
{
}

/* The start-up code of ChibiOS calls this after the data is in place. */
void __late_init(void)
{
	halInit();
	osalSysEnable();
}
