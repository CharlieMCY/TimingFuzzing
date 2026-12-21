/* Shared by the NuttX adapters: they use a driver of NuttX as an application
 * does, through its device file. What the board code of NuttX does for the
 * driver, registering its device and setting its pins, is the file board.c of
 * the adapter. The headers of NuttX and the header of ST for the chip do not go
 * into one file: both define ERROR.
 */
#ifndef NUTTX_ADAPTER_H
#define NUTTX_ADAPTER_H

#include <nuttx/config.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <sys/ioctl.h>

#include "adapter.h"

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#endif

/* ioctl returns -1 and sets errno when the driver fails: an adapter returns
 * the negated errno, which is the value that the driver itself returned.
 */
static inline int32_t driver_rc(int rc)
{
	return rc < 0 ? -errno : rc;
}

/* A signal handler can interrupt a call of the driver. ioctl is not among the
 * functions that POSIX allows there, and the driver holds the lock of its device
 * during the call: a second call would wait for it for ever. An application has
 * to keep to that, and so does an adapter: it does not make this call, and
 * returns REFUSED.
 */
static inline int32_t alone(adapter_call call, uint8_t *data, uint32_t size)
{
	static volatile bool calling;
	int32_t rc;

	if (calling) {
		return REFUSED;
	}
	calling = true;
	rc = call(data, size);
	calling = false;
	return rc;
}

#endif
