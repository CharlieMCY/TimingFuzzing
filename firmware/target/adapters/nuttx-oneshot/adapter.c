/* Adapter of the oneshot timer driver of NuttX on TIM2, through its character
 * device /dev/oneshot0 (include/nuttx/timers/oneshot.h).
 *
 * Calls:
 *   ioctl(OSIOC_START)   ioctl() with OSIOC_START and a struct oneshot_start_s
 *                        of the request: pid 0, the signal SIGUSR1 with the
 *                        buffer as its value, and as ts the value of the data
 *                        in periods of the counter. Each start of a round
 *                        fills a structure of its own, of 64 used in turn.
 *   ioctl(OSIOC_CANCEL)  ioctl() with OSIOC_CANCEL and a struct timespec for
 *                        the time remaining.
 * ioctl() returns the return value of the driver, a status code, or -1 with
 * the reason in errno: the number is the status code or the negated errno.
 *
 * Notification:
 *   "signal"  SIGUSR1, the signal that the start asks for; its value is the
 *             buffer of the request.
 *
 * Calls not made: none. The documentation forbids no call in a callback or
 * with interrupts masked.
 *
 * Set-up: board.c sets PB10 to TIM2_CH3. The driver takes its count rate only
 * from oneshot_initialize(), as a resolution in microseconds: the first
 * adapter_speed() initializes and registers the driver with the rate, opens
 * the device and sets up channel 3; another rate after it gives -1.
 */
#include <nuttx/config.h>

/* The device header of CMSIS before the headers of NuttX, which define CR1 to
 * CR3 as numbers; not stm32l4xx.h, which defines ERROR as <sys/types.h> does.
 */
#include "stm32l496xx.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <time.h>

#include <nuttx/timers/oneshot.h>

#include "adapter.h"

static const char note_signal[] = "signal";

#define DEVICE_PATH	"/dev/oneshot0"
#define TIMER_NUMBER	2	/* TIM2 */
#define NOTE_SIGNO	SIGUSR1
#define START_SLOTS	64

static int fd = -1;
static uint32_t rate;		/* count rate of the counter in Hz */
static uint32_t period_us;	/* period of the counter in microseconds */

static struct oneshot_start_s starts[START_SLOTS];
static unsigned int started;	/* starts of the round */

static void on_signal(int signo, siginfo_t *info, void *context)
{
	core_note(note_signal, info->si_value.sival_ptr, -1);
}

static int32_t result(int ret)
{
	return ret < 0 ? -errno : ret;
}

static int32_t call_start(uint8_t *data, uint32_t size)
{
	unsigned int slot = __atomic_fetch_add(&started, 1, __ATOMIC_RELAXED);
	struct oneshot_start_s *start = &starts[slot % START_SLOTS];
	uint32_t us = data[0] * period_us;

	*start = (struct oneshot_start_s) {
		.pid = 0,
		.event = {
			.sigev_notify = SIGEV_SIGNAL,
			.sigev_signo = NOTE_SIGNO,
			.sigev_value.sival_ptr = data,
		},
		.ts = {
			.tv_sec = us / USEC_PER_SEC,
			.tv_nsec = us % USEC_PER_SEC * NSEC_PER_USEC,
		},
	};
	return result(ioctl(fd, OSIOC_START, (unsigned long)(uintptr_t)start));
}

static int32_t call_cancel(uint8_t *data, uint32_t size)
{
	struct timespec ts;

	return result(ioctl(fd, OSIOC_CANCEL, (unsigned long)(uintptr_t)&ts));
}

const adapter_call adapter_calls[] = {
	call_start,
	call_cancel,
};
const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	started = 0;
}

int adapter_init(void)
{
	struct sigaction act = {
		.sa_sigaction = on_signal,
		.sa_flags = SA_SIGINFO,
	};

	sigemptyset(&act.sa_mask);
	return sigaction(NOTE_SIGNO, &act, NULL) < 0 ? -1 : 0;
}

int adapter_speed(uint32_t hz)
{
	struct oneshot_lowerhalf_s *lower;

	if (fd >= 0)
		return hz == rate ? 0 : -1;
	if (hz == 0 || USEC_PER_SEC % hz != 0 || USEC_PER_SEC / hz > UINT16_MAX)
		return -1;
	lower = oneshot_initialize(TIMER_NUMBER, USEC_PER_SEC / hz);
	if (!lower || oneshot_register(DEVICE_PATH, lower) < 0)
		return -1;
	fd = open(DEVICE_PATH, O_RDONLY);
	if (fd < 0)
		return -1;

	/* Channel 3: PWM mode 2, compare value 1, output on. */
	TIM2->CCR3 = 1;
	TIM2->CCMR2 = (TIM2->CCMR2 & ~(TIM_CCMR2_CC3S | TIM_CCMR2_OC3M)) |
		      TIM_CCMR2_OC3M_0 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_2;
	TIM2->CCER |= TIM_CCER_CC3E;

	rate = hz;
	period_us = USEC_PER_SEC / hz;
	return 0;
}
