/* Shared by the ChibiOS adapters: they use the HAL of ChibiOS only. */
#ifndef CHIBIOS_ADAPTER_H
#define CHIBIOS_ADAPTER_H

#include "hal.h"

#include "adapter.h"

#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

/* The drivers of ChibiOS are state machines: their documentation allows a call
 * only in some states and leaves the rest undefined. An application has to
 * keep to that, and so does an adapter: it does not make a call that the
 * documentation does not allow now, and returns REFUSED.
 */

/* In a callback and while interrupts are masked the documentation allows only
 * the functions of class I and class X, those of class I inside a lock zone:
 *
 *	if (class_i_only()) {
 *		syssts_t zone = osalSysGetStatusAndLockX();
 *		...StartSendI(...);
 *		osalSysRestoreStatusX(zone);
 *	}
 */
static inline bool class_i_only(void)
{
	return __get_IPSR() != 0u || __get_PRIMASK() != 0u;
}

#endif
