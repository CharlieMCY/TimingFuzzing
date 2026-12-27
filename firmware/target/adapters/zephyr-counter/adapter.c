/*
 * Adapter of the counter driver of Zephyr for STM32 timers, on TIM2. Channel 2
 * of the driver is channel 3 of TIM2.
 *
 * counter_set_channel_alarm: counter_set_channel_alarm() on channel 2 with an
 * alarm configuration: the callback below, ticks the value of the data, the
 * buffer as user data, flags 0 (a relative alarm).
 * counter_cancel_channel_alarm: counter_cancel_channel_alarm() on channel 2;
 * after it has returned 0, the compare value of channel 3 is set to the
 * counter.
 * Both return a status code, which is the number.
 *
 * "counter_alarm_callback_t": the callback of the alarm configuration, with
 * the user data that it passes, the buffer of the request, and -1.
 *
 * No call is left out: the documentation forbids neither call in a callback
 * nor with interrupts masked.
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/counter.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>
#include <stm32_ll_tim.h>

#include "adapter.h"

static const char alarm_callback[] = "counter_alarm_callback_t";

#define TIMER_NODE	DT_NODELABEL(timers2)
#define COUNTER_NODE	DT_CHILD(TIMER_NODE, counter)
#define PINS_NODE	DT_CHILD(TIMER_NODE, pwm)
#define TIMER_CLOCK	80000000u	/* APB1 */
#define CHANNEL		2
#define ALARMS		8

PINCTRL_DT_DEFINE(PINS_NODE);

static const struct device *const counter = DEVICE_DT_GET(COUNTER_NODE);

/*
 * Each start takes the next configuration and gives it back if the driver has
 * not accepted the alarm and no other start has taken one since: the
 * configuration of an open alarm stays unchanged.
 */
static struct counter_alarm_cfg alarms[ALARMS];
static atomic_t alarm_next;

static void alarm_done(const struct device *dev, uint8_t chan_id,
		       uint32_t ticks, void *user_data)
{
	core_note(alarm_callback, user_data, -1);
}

static int32_t set_channel_alarm(uint8_t *data, uint32_t size)
{
	atomic_val_t slot = atomic_inc(&alarm_next);
	struct counter_alarm_cfg *cfg = &alarms[slot % ALARMS];
	int ret;

	cfg->callback = alarm_done;
	cfg->ticks = data[0];
	cfg->user_data = data;
	cfg->flags = 0;
	ret = counter_set_channel_alarm(counter, CHANNEL, cfg);
	if (ret != 0)
		atomic_cas(&alarm_next, slot + 1, slot);
	return ret;
}

static int32_t cancel_channel_alarm(uint8_t *data, uint32_t size)
{
	int ret = counter_cancel_channel_alarm(counter, CHANNEL);

	if (ret == 0)
		LL_TIM_OC_SetCompareCH3(TIM2, LL_TIM_GetCounter(TIM2));
	return ret;
}

const adapter_call adapter_calls[] = {
	set_channel_alarm,
	cancel_channel_alarm,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	atomic_clear(&alarm_next);
}

int adapter_init(void)
{
	if (!device_is_ready(counter))
		return -1;
	LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH3, LL_TIM_OCMODE_PWM1);
	LL_TIM_CC_EnableChannel(TIM2, LL_TIM_CHANNEL_CH3);
	if (pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(PINS_NODE),
				PINCTRL_STATE_DEFAULT) < 0)
		return -1;
	return counter_start(counter) == 0 ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	if (hz == 0 || TIMER_CLOCK % hz != 0 || TIMER_CLOCK / hz > 0x10000)
		return -1;
	/*
	 * The update event that loads the prescaler sets the counter to 0; with
	 * the compare value 0 the line stays low.
	 */
	LL_TIM_OC_SetCompareCH3(TIM2, 0);
	LL_TIM_SetPrescaler(TIM2, TIMER_CLOCK / hz - 1);
	LL_TIM_GenerateEvent_UPDATE(TIM2);
	return 0;
}
