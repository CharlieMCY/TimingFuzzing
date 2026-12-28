/* Adapter of the timer driver of RIOT (periph/timer.h) on TIM2. adapter_init()
 * sets the driver up with timer_init() for 1 MHz and puts channel 3 of TIM2,
 * which is channel 2 of the driver, into PWM mode 1 with the output PB10.
 * adapter_speed() accepts 1 MHz only.
 *
 * Calls:
 *   timer_set    timer_set(TIMER_DEV(0), 2, timeout), the timeout in ticks
 *                being the value of the data. Its status code is passed on
 *                as it is.
 *   timer_clear  timer_clear(TIMER_DEV(0), 2). Its status code is passed on
 *                as it is. After a return value of 0 the compare value of
 *                channel 3 is set to the counter.
 *
 * Notification:
 *   timer_cb_t   a call of the callback given to timer_init(), for any
 *                channel.
 *
 * Not made:
 *   timer_set while the time of a request runs, from a timer_set that has
 *   returned 0 until timer_cb_t or until a timer_clear that has returned 0:
 *   the documentation does not say what timer_set does then.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cpu.h"
#include "periph/gpio.h"
#include "periph/timer.h"

#include "adapter.h"

static const char note_timer_cb_t[] = "timer_cb_t";

#define ALARM_DEV	TIMER_DEV(0)		/* TIM2 */
#define ALARM_CHANNEL	2			/* channel 3 of TIM2 */
#define ALARM_HZ	1000000u
#define ALARM_PIN	GPIO_PIN(PORT_B, 10)	/* TIM2_CH3, AF1 */

static volatile bool time_runs;

static void on_alarm(void *arg, int channel)
{
	(void)arg;
	(void)channel;
	time_runs = false;
	core_note(note_timer_cb_t, NULL, -1);
}

static int32_t call_timer_set(uint8_t *data, uint32_t size)
{
	int ret;

	(void)size;
	if (time_runs)
		return ADAPTER_NOT_MADE;
	time_runs = true;
	ret = timer_set(ALARM_DEV, ALARM_CHANNEL, data[0]);
	if (ret != 0)
		time_runs = false;
	return ret;
}

static int32_t call_timer_clear(uint8_t *data, uint32_t size)
{
	int ret;

	(void)data;
	(void)size;
	ret = timer_clear(ALARM_DEV, ALARM_CHANNEL);
	if (ret == 0) {
		TIM2->CCR3 = TIM2->CNT;
		time_runs = false;
	}
	return ret;
}

const adapter_call adapter_calls[] = {
	call_timer_set,
	call_timer_clear,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	time_runs = false;
}

int adapter_init(void)
{
	if (timer_init(ALARM_DEV, ALARM_HZ, on_alarm, NULL) != 0)
		return -1;
	TIM2->CCMR2 = (TIM2->CCMR2 & ~(TIM_CCMR2_CC3S | TIM_CCMR2_OC3FE |
				       TIM_CCMR2_OC3PE | TIM_CCMR2_OC3M)) |
		      TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1;
	TIM2->CCER |= TIM_CCER_CC3E;
	if (gpio_init(ALARM_PIN, GPIO_OUT) != 0)
		return -1;
	gpio_init_af(ALARM_PIN, GPIO_AF1);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == ALARM_HZ ? 0 : -1;
}
