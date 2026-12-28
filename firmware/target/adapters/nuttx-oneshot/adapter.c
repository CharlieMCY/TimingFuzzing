/* Adapter of the oneshot timer driver of NuttX: the character driver
 * /dev/oneshot0 over the STM32 oneshot lower half on TIM2. board.c registers
 * it at boot with oneshot_initialize(2, 1), so TIM2 counts at 1 MHz, and
 * makes PB10 the output of channel 3 of TIM2, in PWM mode 2 with the compare
 * value 1.
 *
 * Calls:
 * - ioctl(OSIOC_START): ioctl(fd, OSIOC_START, &start_arg). In its struct
 *   oneshot_start_s, pid is 0, the calling task; event is SIGEV_SIGNAL with
 *   SIGUSR1 and the buffer as its value; ts is the value of the data in
 *   periods of the counter, 1 microsecond each.
 * - ioctl(OSIOC_CANCEL): ioctl(fd, OSIOC_CANCEL, &remaining), with a struct
 *   timespec for the time remaining.
 * Where ioctl() returns -1, the number is the negated errno; otherwise it is
 * what ioctl() returns.
 *
 * Notifications:
 * - "signal": SIGUSR1, which the driver sends to the task of the start. The
 *   buffer is its value; it reports no number of data units.
 *
 * Calls that are not made:
 * - ioctl(OSIOC_START) while the time of a request runs: from a start that
 *   the driver has accepted until its signal, or until an ioctl(OSIOC_CANCEL)
 *   that the driver has accepted. The hardware: "A start is not made while
 *   the time of a request runs: the documentation does not say what a start
 *   does then."
 */
#include <nuttx/config.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <time.h>

#include <nuttx/timers/oneshot.h>

#include "adapter.h"

static const char NOTE_SIGNAL[] = "signal";

#define ONESHOT_PATH	"/dev/oneshot0"
#define COUNT_HZ	1000000

static int oneshot_fd = -1;
static struct oneshot_start_s start_arg;
static volatile sig_atomic_t running;

static void on_signal(int signo, siginfo_t *info, void *context)
{
	running = 0;
	core_note(NOTE_SIGNAL, info->si_value.sival_ptr, -1);
}

static int32_t ioctl_start(uint8_t *data, uint32_t size)
{
	int ret;

	if (running)
		return ADAPTER_NOT_MADE;
	start_arg.pid = 0;
	start_arg.event.sigev_notify = SIGEV_SIGNAL;
	start_arg.event.sigev_signo = SIGUSR1;
	start_arg.event.sigev_value.sival_ptr = data;
	start_arg.ts.tv_sec = 0;
	start_arg.ts.tv_nsec = data[0] * (NSEC_PER_SEC / COUNT_HZ);
	running = 1;
	ret = ioctl(oneshot_fd, OSIOC_START,
		    (unsigned long)(uintptr_t)&start_arg);
	if (ret < 0) {
		ret = -errno;
		running = 0;
	}
	return ret;
}

static int32_t ioctl_cancel(uint8_t *data, uint32_t size)
{
	struct timespec remaining;
	int was = running;
	int ret;

	running = 0;
	ret = ioctl(oneshot_fd, OSIOC_CANCEL,
		    (unsigned long)(uintptr_t)&remaining);
	if (ret < 0) {
		ret = -errno;
		running = was;
	}
	return ret;
}

const adapter_call adapter_calls[] = {
	ioctl_start,
	ioctl_cancel,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	running = 0;
}

int adapter_init(void)
{
	struct sigaction act = {
		.sa_sigaction = on_signal,
		.sa_flags = SA_SIGINFO,
	};

	oneshot_fd = open(ONESHOT_PATH, O_RDONLY);
	if (oneshot_fd < 0)
		return -1;
	sigemptyset(&act.sa_mask);
	if (sigaction(SIGUSR1, &act, NULL) < 0)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == COUNT_HZ ? 0 : -1;
}
