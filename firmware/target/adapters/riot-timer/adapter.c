/* Adapter of the timer driver of RIOT (periph/timer.h) for TIM2, the timer
 * TIMER_DEV(0) of the board. Channel 3 of TIM2 is channel 2 of the driver,
 * which counts the channels of a timer from 0.
 *
 * timer_set    timer_set(TIMER_DEV(0), 2, timeout), the timeout being the
 *              value of the data. The number is the status code it returns.
 * timer_clear  timer_clear(TIMER_DEV(0), 2). The number is the status code it
 *              returns. If it is 0, the compare value of channel 3 is then set
 *              to the counter.
 *
 * timer_cb_t   a call of the callback that timer_init() is given, with any
 *              channel. It names no request and reports no number of data
 *              units.
 *
 * Every call is made: the documentation forbids neither call at any moment or
 * in any place.
 */

#include <stddef.h>
#include <stdint.h>

#include "cpu.h"
#include "periph/gpio.h"
#include "periph/timer.h"

#include "adapter.h"

static const char note_timer_cb_t[] = "timer_cb_t";

#define ALARM_DEV	TIMER_DEV(0)
#define ALARM_CHAN	2
#define ALARM_PIN	GPIO_PIN(PORT_B, 10)
#define ALARM_INIT_HZ	1000000u /* until the first adapter_speed() */

static void alarm_cb(void *arg, int channel)
{
	(void)arg;
	(void)channel;
	core_note(note_timer_cb_t, NULL, -1);
}

static int32_t call_timer_set(uint8_t *data, uint32_t size)
{
	(void)size;
	return timer_set(ALARM_DEV, ALARM_CHAN, data[0]);
}

static int32_t call_timer_clear(uint8_t *data, uint32_t size)
{
	int ret;

	(void)data;
	(void)size;
	ret = timer_clear(ALARM_DEV, ALARM_CHAN);
	if (ret == 0)
		TIM2->CCR3 = TIM2->CNT;
	return ret;
}

const adapter_call adapter_calls[] = {
	call_timer_set,
	call_timer_clear,
};

const unsigned adapter_call_count = sizeof(adapter_calls) /
				    sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	if (timer_init(ALARM_DEV, ALARM_INIT_HZ, alarm_cb, NULL) != 0)
		return -1;
	/* channel 3 in PWM mode 1, its output on PB10 */
	TIM2->CCMR2 |= TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1;
	TIM2->CCER |= TIM_CCER_CC3E;
	if (gpio_init(ALARM_PIN, GPIO_OUT) != 0)
		return -1;
	gpio_init_af(ALARM_PIN, GPIO_AF1);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	/* timer_init() sets the counter to 0 */
	TIM2->CCR3 = 0;
	timer_stop(ALARM_DEV);
	return timer_init(ALARM_DEV, hz, alarm_cb, NULL) == 0 ? 0 : -1;
}
