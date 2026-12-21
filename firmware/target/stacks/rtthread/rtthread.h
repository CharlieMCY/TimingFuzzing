/* Shared by the RT-Thread adapters: they use the device interface of RT-Thread
 * only.
 */
#ifndef RTTHREAD_ADAPTER_H
#define RTTHREAD_ADAPTER_H

#include <rtthread.h>
#include <rtdevice.h>

#include "adapter.h"

#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

/* rt_device_write returns the number of units that the device has taken, and 0
 * with the reason in the errno of the thread. An adapter returns 0 if the
 * device has taken all units, the number if it has taken a part of them, and
 * the errno if it has taken none. If the errno then gives no reason, the
 * adapter returns UNEXPLAINED instead: a value of the adapter, in no list of
 * return values of the driver.
 */
#define UNEXPLAINED (-1001)

static inline int32_t device_write(rt_device_t device, const void *data, uint32_t size)
{
	rt_ssize_t taken;

	rt_set_errno(RT_EOK);
	taken = rt_device_write(device, 0, data, size);
	if (taken == (rt_ssize_t)size) {
		return 0;
	}
	if (taken != 0) {
		return (int32_t)taken;
	}
	return rt_get_errno() != RT_EOK ? (int32_t)rt_get_errno() : UNEXPLAINED;
}

#endif
