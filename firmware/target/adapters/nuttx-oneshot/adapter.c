/* Oneshot timer of NuttX: 0 ioctl with OSIOC_START, 4 us for each data unit, 1 ioctl
 * with OSIOC_CANCEL. Device "/dev/oneshot0": TIM2 at 1 MHz; board.c registers it. C is
 * the signal of the driver, SIGUSR1. The start gives it the buffer of the request as
 * its value, so it names the request; it tells no amount.
 *
 * Call 0 returns the return value of the driver. Call 1 returns 0 if time was left and
 * 1 if none was left. A failure of either returns the negated errno, which is what the
 * driver itself returned.
 *
 * Not made: call 0 while a time runs, because the documentation does not say what
 * happens to it. A time runs from a start that the driver has accepted until its
 * notification, or until a stop that the driver has accepted. Also any call while
 * another call of the driver runs: POSIX does not allow ioctl in a signal handler that
 * has interrupted it, and the call would wait for the lock of the device for ever.
 */
#include <stddef.h>
#include <string.h>
#include <time.h>

#include <nuttx/timers/oneshot.h>

#include "../../stacks/nuttx/nuttx.h"

#define UNIT_NS 4000u /* 4 us; ADAPTER_SIZE_MAX units stay below a second */

static int fd;
static struct oneshot_start_s requests[ADAPTER_REQUESTS]; /* what each start hands over */
static const void *volatile running; /* buffer of the request whose time runs, or NULL */

static void on_signal(int signo, siginfo_t *info, void *context)
{
	const void *data = info->si_value.sival_ptr;

	if (data == running) {
		running = NULL;
	}
	bench_note('C', data, -1);
}

static int32_t do_start(uint8_t *data, uint32_t size)
{
	struct oneshot_start_s *request = &requests[bench_request(data)];
	int32_t rc;

	if (running != NULL) {
		return REFUSED;
	}
	*request = (struct oneshot_start_s){
		.pid = 0, /* the calling task */
		.event = {
			.sigev_notify = SIGEV_SIGNAL,
			.sigev_signo = SIGUSR1,
			.sigev_value.sival_ptr = data,
		},
		.ts.tv_nsec = size * UNIT_NS,
	};
	running = data; /* before the call: the signal can come during it */
	rc = driver_rc(ioctl(fd, OSIOC_START, (unsigned long)(uintptr_t)request));
	if (rc < 0) {
		running = NULL;
	}
	return rc;
}

static int32_t do_stop(uint8_t *data, uint32_t size)
{
	struct timespec left = { 0 };
	int32_t rc;

	rc = driver_rc(ioctl(fd, OSIOC_CANCEL, (unsigned long)(uintptr_t)&left));
	if (rc < 0) {
		return rc;
	}
	running = NULL;
	return left.tv_sec != 0 || left.tv_nsec != 0 ? 0 : 1;
}

static int32_t start(uint8_t *data, uint32_t size)
{
	return alone(do_start, data, size);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return alone(do_stop, data, size);
}

const adapter_call adapter_calls[] = { start, stop };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	running = NULL;
	memset(requests, 0, sizeof(requests));
}

int adapter_init(void)
{
	struct sigaction action = {
		.sa_sigaction = on_signal,
		.sa_flags = SA_SIGINFO,
	};

	sigemptyset(&action.sa_mask);
	if (sigaction(SIGUSR1, &action, NULL) != 0) {
		return -1;
	}
	fd = open("/dev/oneshot0", O_RDONLY);
	return fd < 0 ? -1 : 0;
}

/* The rate is fixed. */
int adapter_speed(uint32_t hz)
{
	return hz == 1000000 ? 0 : -1;
}
