/* RIOT timer: 0 timer_set with 4 ticks for each data unit, 1 timer_clear. Device
 * TIMER_DEV(0), which is TIM2 and counts at 1 MHz, with the channel number 2. C is the
 * callback of timer_init for this channel, O is the callback for another channel;
 * neither names a request or an amount. Each call returns the return value of the
 * driver.
 *
 * Not made: timer_set while a time runs, because the documentation does not say what
 * happens to that time. A time runs from a timer_set that the driver has accepted
 * until C, or until a timer_clear that the driver has accepted.
 *
 * PB10 is the output of the channel: high while the counter is below the value to
 * which the driver has set the channel. A cleared time leaves this value, and the pin
 * stays high until it has passed. So timer_set runs with the pin held low, and every
 * request has an edge of its own.
 */
#include <stddef.h>

#include <periph/gpio.h>
#include <periph/timer.h>

#include "adapter.h"

#define CHANNEL 2
#define COUNTER_HZ 1000000u
#define TICKS_PER_UNIT 4u

static const uint8_t *volatile running; /* names the request whose time runs, or NULL */

static void on_timer(void *arg, int channel)
{
	(void)arg;

	if (channel == CHANNEL) {
		running = NULL;
		bench_note('C', NULL, -1);
	} else {
		bench_note('O', NULL, -1);
	}
}

static int32_t set(uint8_t *data, uint32_t size)
{
	const uint32_t mode = GPIOB->MODER; /* already low, if this call comes while another one runs */
	int rc;

	if (running != NULL) {
		return REFUSED;
	}
	running = data;
	GPIOB->MODER = (mode & ~GPIO_MODER_MODE10) | GPIO_MODER_MODE10_0;
	rc = timer_set(TIMER_DEV(0), CHANNEL, TICKS_PER_UNIT * size);
	GPIOB->MODER = mode;
	if (rc != 0 && running == data) { /* a callback can have started another time */
		running = NULL;
	}
	return rc;
}

static int32_t clear(uint8_t *data, uint32_t size)
{
	int rc;

	(void)data;
	(void)size;

	rc = timer_clear(TIMER_DEV(0), CHANNEL);
	if (rc == 0) {
		running = NULL;
	}
	return rc;
}

const adapter_call adapter_calls[] = { set, clear };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	running = NULL;
}

int adapter_init(void)
{
	const gpio_t pin = GPIO_PIN(PORT_B, 10);

	if (timer_init(TIMER_DEV(0), COUNTER_HZ, on_timer, NULL) != 0) {
		return -1;
	}
	TIM2->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1; /* PWM mode 1: high below the compare value */
	TIM2->CCER = TIM_CCER_CC3E;
	gpio_init(pin, GPIO_OUT);
	gpio_clear(pin);
	gpio_init_af(pin, GPIO_AF1);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == COUNTER_HZ ? 0 : -1;
}
