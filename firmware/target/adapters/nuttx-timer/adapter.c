/* Adapter of the timer driver of NuttX: TIM2 as /dev/timer0, which board.c
 * registers. adapter_init() catches SIGUSR1 with sigaction(), opens the device
 * and asks with ioctl(TCIOC_NOTIFICATION) for SIGUSR1 to this task, not
 * periodic.
 *
 * Calls:
 * - ioctl(TCIOC_START): ioctl(fd, TCIOC_SETTIMEOUT, t), then
 *   ioctl(fd, TCIOC_START, 0). t is the time of the request in microseconds:
 *   the value of its data times 1000000 / hz, the speed of adapter_speed().
 * - ioctl(TCIOC_STOP): ioctl(fd, TCIOC_STOP, 0).
 * - ioctl(TCIOC_GETSTATUS): TCFLAGS_ACTIVE: ioctl(fd, TCIOC_GETSTATUS,
 *   &status), then the flag TCFLAGS_ACTIVE of status.flags.
 *
 * Numbers: the number of an ioctl() is its return value, or the negated errno
 * if it returns -1. The start gives the number of TCIOC_START; if
 * TCIOC_SETTIMEOUT returns -1, the start ends with its negated errno, without
 * TCIOC_START. The query gives 1 if TCFLAGS_ACTIVE is set, 0 if it is not,
 * and the negated errno if TCIOC_GETSTATUS returns -1.
 *
 * Notifications:
 * - signal: the handler of SIGUSR1. It names no request (0) and reports no
 *   number of data units (-1).
 *
 * Calls not made: none. The documentation forbids no call in a signal handler
 * or with interrupts masked.
 */
#include <nuttx/config.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <arch/board/board.h>
#include <nuttx/timers/timer.h>

/* stm32l4xx.h names registers CR1 to CR3 like macros of termios.h, and an
 * enumerator ERROR like NuttX.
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

static int timer_fd = -1;
static uint32_t period_us;	/* period of the counter at the speed */
static struct timer_notify_s timer_notify;

static void on_signal(int signo)
{
	core_note(note_signal, NULL, -1);
}

static int32_t call_start(uint8_t *data, uint32_t size)
{
	int ret;

	ret = ioctl(timer_fd, TCIOC_SETTIMEOUT,
		    (unsigned long)data[0] * period_us);
	if (ret < 0)
		return -errno;
	ret = ioctl(timer_fd, TCIOC_START, 0);
	return ret < 0 ? -errno : ret;
}

static int32_t call_stop(uint8_t *data, uint32_t size)
{
	int ret = ioctl(timer_fd, TCIOC_STOP, 0);

	return ret < 0 ? -errno : ret;
}

static int32_t call_active(uint8_t *data, uint32_t size)
{
	struct timer_status_s status = { 0 };

	if (ioctl(timer_fd, TCIOC_GETSTATUS,
		  (unsigned long)(uintptr_t)&status) < 0)
		return -errno;
	return (status.flags & TCFLAGS_ACTIVE) ? 1 : 0;
}

const adapter_call adapter_calls[] = {
	call_start,
	call_stop,
	call_active,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	struct sigaction act;

	/* TIM2: its counter enable as trigger output */
	TIM2->CR2 = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_0;

	/* TIM4: 1 MHz, period 4, channel 4 high for 2, gated by ITR1 (TIM2) */
	RCC->APB1ENR1 |= RCC_APB1ENR1_TIM4EN;
	(void)RCC->APB1ENR1;
	TIM4->PSC = STM32_TIM4_CLKIN / 1000000 - 1;
	TIM4->ARR = 4 - 1;
	TIM4->CCR4 = 2;
	TIM4->CCMR2 = TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4PE;
	TIM4->CCER = TIM_CCER_CC4E;
	TIM4->SMCR = TIM_SMCR_TS_0 | TIM_SMCR_SMS_2 | TIM_SMCR_SMS_0;
	TIM4->EGR = TIM_EGR_UG;
	TIM4->CR1 = TIM_CR1_CEN;

	/* PB9: TIM4_CH4, alternate function 2 */
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
	(void)RCC->AHB2ENR;
	GPIOB->AFR[1] = (GPIOB->AFR[1] & ~GPIO_AFRH_AFSEL9) |
			(2u << GPIO_AFRH_AFSEL9_Pos);
	GPIOB->OTYPER &= ~GPIO_OTYPER_OT9;
	GPIOB->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED9;
	GPIOB->PUPDR &= ~GPIO_PUPDR_PUPD9;
	GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;

	memset(&act, 0, sizeof(act));
	act.sa_handler = on_signal;
	sigemptyset(&act.sa_mask);
	if (sigaction(TIMER_SIGNO, &act, NULL) < 0)
		return -1;

	timer_fd = open(TIMER_PATH, O_RDONLY);
	if (timer_fd < 0)
		return -1;

	timer_notify.pid = getpid();
	timer_notify.periodic = false;
	timer_notify.event.sigev_notify = SIGEV_SIGNAL;
	timer_notify.event.sigev_signo = TIMER_SIGNO;
	timer_notify.event.sigev_value.sival_ptr = NULL;
	if (ioctl(timer_fd, TCIOC_NOTIFICATION,
		  (unsigned long)(uintptr_t)&timer_notify) < 0)
		return -1;
	return 0;
}

/* TCIOC_SETTIMEOUT takes whole microseconds. */
int adapter_speed(uint32_t hz)
{
	if (hz == 0 || 1000000u % hz)
		return -1;
	period_us = 1000000u / hz;
	return 0;
}
