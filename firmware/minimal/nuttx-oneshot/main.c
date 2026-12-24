/* A oneshot timer of an STM32 that is cancelled at about the moment at which it expires,
 * and the oneshot timer after it (/dev/oneshot2: TIM2 with a resolution of 1 us).
 *
 * Each run starts a timer of 100 us, cancels it after a delay, and starts a timer of
 * 20 ms. Right is: the signal of the second timer comes after 20 ms. After the cancel
 * the program also looks whether the interrupt of the timer is pending in the NVIC.
 */
#include <nuttx/config.h>

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/ioctl.h>

#include <nuttx/timers/oneshot.h>

static void put(const char *text)
{
	fputs(text, stdout);
	fflush(stdout);
}

#include "sweep.h"

#define CYCLES_PER_MS 80000u
#define NVIC_ISPR0    (*(volatile uint32_t *)0xE000E200u) /* interrupts 0 to 31 that are pending */
#define TIM2_PENDING  (1u << 28)                          /* TIM2 is interrupt 28 of an STM32L4 */

static volatile int second;     /* the second timer has been started */
static volatile uint32_t began; /* when */

static void on_signal(int signo, siginfo_t *info, void *context)
{
	if (!second) {
		note("first timer: signal");
	} else if (cycles() - began < 10u * CYCLES_PER_MS) {
		note("second timer: signal at once");
	} else {
		note("second timer: signal after 20 ms");
	}
}

int main(int argc, char *argv[])
{
	struct sigaction action = { .sa_sigaction = on_signal, .sa_flags = SA_SIGINFO };
	struct oneshot_start_s first = { .event = { .sigev_notify = SIGEV_SIGNAL, .sigev_signo = SIGUSR1 },
					 .ts = { .tv_nsec = 100000 } };
	struct oneshot_start_s next = { .event = { .sigev_notify = SIGEV_SIGNAL, .sigev_signo = SIGUSR1 },
					.ts = { .tv_nsec = 20000000 } };
	struct timespec left;
	int fd = open("/dev/oneshot2", O_RDONLY);

	sigaction(SIGUSR1, &action, NULL);
	sweep_init();
	put("OSIOC_START with 100 us, OSIOC_CANCEL after a delay in CPU cycles (80 MHz), "
	    "then OSIOC_START with 20 ms\n");
	for (uint32_t delay = 0; delay <= 12000; delay += 8) {
		run_begin();
		second = 0;
		ioctl(fd, OSIOC_START, (unsigned long)&first);
		wait_cycles(cycles(), delay);
		ioctl(fd, OSIOC_CANCEL, (unsigned long)&left);
		if (NVIC_ISPR0 & TIM2_PENDING) {
			note("after the cancel the timer interrupt is pending in the NVIC");
		}
		began = cycles();
		second = 1;
		ioctl(fd, OSIOC_START, (unsigned long)&next);
		wait_cycles(cycles(), 30u * CYCLES_PER_MS);
		run_end(delay);
	}
	sweep_done();
	return 0;
}
