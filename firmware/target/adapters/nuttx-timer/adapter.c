/* NuttX timer: 0 ioctl with TCIOC_SETTIMEOUT, 4 us for each data unit, and, if that
 * succeeded, ioctl with TCIOC_START; 1 ioctl with TCIOC_STOP; 2 ioctl with
 * TCIOC_GETSTATUS. Device "/dev/timer0", which is TIM2 at 1 MHz; the board code registers
 * it and sets up the pin that shows it. C is SIGUSR1, the signal of the driver. The
 * adapter asks for it once, with TCIOC_NOTIFICATION, not periodic, for the calling task.
 * It names neither a request nor an amount.
 *
 * If an ioctl fails, the call returns the negated errno. Otherwise call 0 returns what
 * ioctl returns for TCIOC_START, call 1 what it returns for TCIOC_STOP, and call 2
 * returns 1 if the status has the flag TCFLAGS_ACTIVE, else 0.
 *
 * Not made: call 0 while a time runs. The documentation does not say what happens to it.
 * A time runs from a start that the driver has accepted until its signal, or until a stop
 * that the driver has accepted.
 *
 * Not made: any call while another call of the driver runs. The signal can interrupt a
 * call; ioctl is not among the functions that POSIX allows there, and the driver holds
 * the lock of its device during the call.
 */
#include <stdbool.h>
#include <stddef.h>
#include <unistd.h>

#include <nuttx/timers/timer.h>

#include "../../stacks/nuttx/nuttx.h"

#define CLOCK_HZ 1000000u /* fixed */
#define UNIT_US 4u /* time of one data unit */

static int timer; /* descriptor of the device */
static volatile bool running; /* a time was started, and has neither ended nor been stopped */

static void on_signal(int signo)
{
	running = false;
	bench_note('C', NULL, -1);
}

static int32_t do_start(uint8_t *data, uint32_t size)
{
	int32_t rc;

	if (running) {
		return REFUSED;
	}
	rc = driver_rc(ioctl(timer, TCIOC_SETTIMEOUT, (unsigned long)(size * UNIT_US)));
	if (rc < 0) {
		return rc;
	}
	running = true; /* stored first: the signal can come before ioctl returns */
	rc = driver_rc(ioctl(timer, TCIOC_START, 0));
	if (rc < 0) {
		running = false;
	}
	return rc;
}

static int32_t do_stop(uint8_t *data, uint32_t size)
{
	int32_t rc = driver_rc(ioctl(timer, TCIOC_STOP, 0));

	if (rc >= 0) {
		running = false;
	}
	return rc;
}

static int32_t do_get_status(uint8_t *data, uint32_t size)
{
	struct timer_status_s status;
	int32_t rc;

	rc = driver_rc(ioctl(timer, TCIOC_GETSTATUS, (unsigned long)((uintptr_t)&status)));
	if (rc < 0) {
		return rc;
	}
	return (status.flags & TCFLAGS_ACTIVE) != 0 ? 1 : 0;
}

static int32_t start(uint8_t *data, uint32_t size)
{
	return alone(do_start, data, size);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return alone(do_stop, data, size);
}

static int32_t get_status(uint8_t *data, uint32_t size)
{
	return alone(do_get_status, data, size);
}

const adapter_call adapter_calls[] = { start, stop, get_status };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	running = false;
}

int adapter_init(void)
{
	static struct timer_notify_s notify; /* stays valid: the driver gets a pointer to it */
	struct sigaction action = { 0 };

	timer = open("/dev/timer0", O_RDONLY);
	if (timer < 0) {
		return -1;
	}

	action.sa_handler = on_signal;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGUSR1, &action, NULL) != 0) {
		return -1;
	}

	notify.pid = getpid();
	notify.periodic = false;
	notify.event.sigev_notify = SIGEV_SIGNAL;
	notify.event.sigev_signo = SIGUSR1;
	notify.event.sigev_value.sival_ptr = NULL;
	if (ioctl(timer, TCIOC_NOTIFICATION, (unsigned long)((uintptr_t)&notify)) < 0) {
		return -1;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == CLOCK_HZ ? 0 : -1;
}
