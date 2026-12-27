/* The timer driver of an STM32 (/dev/timer0: TIM2), with a signal as its notification,
 * not periodic: a timer that runs to its end, a timer that is stopped, and the timer
 * after each of them.
 *
 * Each run sets a timeout of 20 ms and starts the timer. The runs of the second part
 * stop it after 5 ms. A run takes 40 ms and notes each signal with its time after the
 * start. Right is: one signal 20 ms after the start for a timer that is not stopped,
 * and no signal for one that is stopped. Before each start the program also looks
 * whether the interrupt of the timer is pending in the NVIC, and 10 ms after the start
 * of a timer that is not stopped whether the driver says that it is running.
 */
#include <nuttx/config.h>

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <nuttx/timers/timer.h>

static void put(const char *text)
{
	fputs(text, stdout);
	fflush(stdout);
}

#include "sweep.h"

#define CYCLES_PER_MS 80000u
#define NVIC_ISPR0    (*(volatile uint32_t *)0xE000E200u) /* interrupts 0 to 31 that are pending */
#define TIM2_PENDING  (1u << 28)                          /* TIM2 is interrupt 28 of an STM32L4 */

static volatile uint32_t began;   /* when the timer of this run was started */
static volatile uint32_t stopped; /* when it was stopped, 0 if it was not */

static void on_signal(int signo)
{
	uint32_t now = cycles();

	if (now - began < CYCLES_PER_MS) {
		note("signal at once after the start");
	} else if (stopped != 0 && now - stopped < CYCLES_PER_MS) {
		note("signal at once after the stop");
	} else if (now - began > 19u * CYCLES_PER_MS && now - began < 21u * CYCLES_PER_MS) {
		note("signal 20 ms after the start");
	} else {
		note("signal at another time");
	}
}

int main(int argc, char *argv[])
{
	struct sigaction action = { .sa_handler = on_signal };
	struct timer_notify_s notify = { .event = { .sigev_notify = SIGEV_SIGNAL, .sigev_signo = SIGUSR1 },
					 .pid = getpid(), .periodic = false };
	struct timer_status_s status;
	int fd = open("/dev/timer0", O_RDONLY);

	sigaction(SIGUSR1, &action, NULL);
	ioctl(fd, TCIOC_NOTIFICATION, (unsigned long)&notify);
	sweep_init();
	put("runs 0 to 5: TCIOC_SETTIMEOUT with 20 ms, TCIOC_START; "
	    "runs 6 to 11: the same, and TCIOC_STOP after 5 ms\n");
	for (uint32_t run = 0; run < 12; run++) {
		run_begin();
		stopped = 0;
		ioctl(fd, TCIOC_SETTIMEOUT, 20000ul);
		if (NVIC_ISPR0 & TIM2_PENDING) {
			note("before the start the timer interrupt is pending in the NVIC");
		}
		began = cycles();
		if (ioctl(fd, TCIOC_START, 0) < 0) {
			note("TCIOC_START fails");
		}
		if (run >= 6) {
			wait_cycles(began, 5u * CYCLES_PER_MS);
			stopped = cycles();
			if (ioctl(fd, TCIOC_STOP, 0) < 0) {
				note("TCIOC_STOP fails");
			}
		} else {
			wait_cycles(began, 10u * CYCLES_PER_MS);
			if (ioctl(fd, TCIOC_GETSTATUS, (unsigned long)&status) == 0 && !(status.flags & TCFLAGS_ACTIVE)) {
				note("after 10 ms the timer is not running");
			}
		}
		wait_cycles(began, 40u * CYCLES_PER_MS);
		run_end(run);
	}
	sweep_done();
	return 0;
}
