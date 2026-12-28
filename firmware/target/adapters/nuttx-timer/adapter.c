/* Adapter of the timer driver of NuttX (include/nuttx/timers/timer.h) on
 * TIM2, which board.c registers as /dev/timer0.
 *
 * Calls:
 * start: ioctl(TCIOC_SETTIMEOUT) with the time of the request, the value of
 *   its data in microseconds, which are periods of the counter at 1 MHz; then
 *   ioctl(TCIOC_START). If TCIOC_SETTIMEOUT fails, its number is returned and
 *   TCIOC_START is not called.
 * stop: ioctl(TCIOC_STOP).
 * query: ioctl(TCIOC_GETSTATUS): 1 if TCFLAGS_ACTIVE is set in the flags of
 *   the status, 0 if not.
 * ioctl() returns 0 on success, which is passed on, or -1 on failure, and then
 * the negated errno is passed on, by the query too.
 *
 * Notifications:
 * "signal": the signal SIGUSR1 to this task, which TCIOC_NOTIFICATION sets up
 *   without periodic notifications. It names no request and reports no number
 *   of data units.
 *
 * Calls not made, as the hardware says:
 * - every call in the handler of the signal: "No call of the driver is made
 *   in a callback: there a call does not always return."
 * - a start while a time runs: "A start is not made while the time of a
 *   request runs: the documentation does not say what a start does then. A
 *   time runs from a start that the driver has accepted until its
 *   notification, or until a stop that the driver has accepted."
 */
#include <nuttx/config.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <nuttx/timers/timer.h>

/* stm32l4xx.h names register fields CR1 to CR3, which <sys/ioctl.h> defines,
 * and an enumerator ERROR, which NuttX declares too.
 */
#undef CR1
#undef CR2
#undef CR3
#define ERROR STM32L4XX_ERROR
#include "stm32l4xx.h"
#undef ERROR

#include "adapter.h"

static const char note_signal[] = "signal";

#define TIMER_PATH	"/dev/timer0"
#define TIMER_SIGNO	SIGUSR1
#define TIMER_HZ	1000000u

static int fd = -1;
static volatile bool running;	/* a time runs */

static void timer_signal(int signo, siginfo_t *info, void *context)
{
	running = false;
	core_note(note_signal, NULL, -1);
}

/* The handler runs with its signal blocked (sa_mask). */
static bool in_callback(void)
{
	sigset_t mask;

	sigprocmask(SIG_BLOCK, NULL, &mask);
	return sigismember(&mask, TIMER_SIGNO) == 1;
}

static int32_t number(int ret)
{
	return ret < 0 ? -errno : ret;
}

static int32_t timer_start(uint8_t *data, uint32_t size)
{
	int32_t ret;

	if (in_callback() || running)
		return ADAPTER_NOT_MADE;

	ret = number(ioctl(fd, TCIOC_SETTIMEOUT, (unsigned long)data[0]));
	if (ret != 0)
		return ret;

	running = true;
	ret = number(ioctl(fd, TCIOC_START, 0));
	if (ret != 0)
		running = false;
	return ret;
}

static int32_t timer_stop(uint8_t *data, uint32_t size)
{
	int32_t ret;

	if (in_callback())
		return ADAPTER_NOT_MADE;

	ret = number(ioctl(fd, TCIOC_STOP, 0));
	if (ret == 0)
		running = false;
	return ret;
}

static int32_t timer_status(uint8_t *data, uint32_t size)
{
	struct timer_status_s status = { 0 };
	int32_t ret;

	if (in_callback())
		return ADAPTER_NOT_MADE;

	ret = number(ioctl(fd, TCIOC_GETSTATUS,
			   (unsigned long)(uintptr_t)&status));
	if (ret < 0)
		return ret;
	return (status.flags & TCFLAGS_ACTIVE) ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	timer_start,
	timer_stop,
	timer_status,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	running = false;
}

int adapter_init(void)
{
	struct sigaction act = { 0 };
	struct timer_notify_s notify = { 0 };

	fd = open(TIMER_PATH, O_RDONLY);
	if (fd < 0)
		return -1;

	act.sa_sigaction = timer_signal;
	act.sa_flags = SA_SIGINFO;
	sigemptyset(&act.sa_mask);
	sigaddset(&act.sa_mask, TIMER_SIGNO);
	if (sigaction(TIMER_SIGNO, &act, NULL) < 0)
		return -1;

	notify.pid = getpid();
	notify.periodic = false;
	notify.event.sigev_notify = SIGEV_SIGNAL;
	notify.event.sigev_signo = TIMER_SIGNO;
	notify.event.sigev_value.sival_ptr = NULL;
	if (ioctl(fd, TCIOC_NOTIFICATION,
		  (unsigned long)(uintptr_t)&notify) < 0)
		return -1;

	/* TIM2 gives "counter enabled" as its trigger output. */
	TIM2->CR2 = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_0;

	/* TIM4 counts at 1 MHz with a period of 4 while its gate, TIM2 (ITR1),
	 * is high; channel 4 is high for the second half of the period.
	 */
	RCC->APB1ENR1 |= RCC_APB1ENR1_TIM4EN;
	(void)RCC->APB1ENR1;
	TIM4->PSC = 80 - 1;
	TIM4->ARR = 4 - 1;
	TIM4->CCR4 = 2;
	TIM4->CCMR2 = TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4M_0 |
		      TIM_CCMR2_OC4PE;
	TIM4->CCER = TIM_CCER_CC4E;
	TIM4->SMCR = TIM_SMCR_TS_0;
	TIM4->SMCR |= TIM_SMCR_SMS_2 | TIM_SMCR_SMS_0;
	TIM4->EGR = TIM_EGR_UG;
	TIM4->CR1 = TIM_CR1_CEN;

	/* PB9: TIM4_CH4, alternate function 2. */
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	GPIOB->AFR[1] = (GPIOB->AFR[1] & ~GPIO_AFRH_AFSEL9) |
			(2u << GPIO_AFRH_AFSEL9_Pos);
	GPIOB->OSPEEDR = (GPIOB->OSPEEDR & ~GPIO_OSPEEDR_OSPEED9) |
			 GPIO_OSPEEDR_OSPEED9_1;
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;

	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == TIMER_HZ ? 0 : -1;
}
