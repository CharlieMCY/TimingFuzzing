/* What the core expects around it, from ChibiOS: the HAL, which sets the
 * clock, is started before main().
 */
#include "hal.h"

/* The start-up code of ChibiOS calls this after the data is in place. */
void __late_init(void)
{
	halInit();
	osalSysEnable();
}
