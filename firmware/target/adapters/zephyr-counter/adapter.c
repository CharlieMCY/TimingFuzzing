/*
 * Adapter of the Zephyr counter driver of TIM2 (st,stm32-counter). The alarm
 * is on channel 3 of TIM2, which is channel 2 of the driver.
 *
 * Calls:
 * - counter_set_channel_alarm: counter_set_channel_alarm() on channel 2, with
 *   an alarm of data[0] ticks relative to the counter reading of the call, no
 *   flags, the callback alarm_callback() and the buffer as user data. It
 *   returns a status code, which is the number.
 * - counter_cancel_channel_alarm: counter_cancel_channel_alarm() on channel 2.
 *   It returns a status code, which is the number. After a return of 0 the
 *   adapter sets the compare value of channel 3 to the counter.
 *
 * Notifications:
 * - NOTE_WHOLE, "counter_alarm_callback_t": a call of alarm_callback(). Its
 *   user data is the buffer of the request; it reports no number of data
 *   units.
 *
 * Calls not made: neither call is made while another call of the driver is in
 * progress, as in a callback that interrupts a call. The documentation of both
 * functions: "API is not thread safe."
 */

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/counter.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/sys/util.h>
#include <stm32_ll_tim.h>

#include "adapter.h"

static const char NOTE_WHOLE[] = "counter_alarm_callback_t";

#define TIMER_NODE DT_NODELABEL(timers2)
#define ALARM_CHANNEL 2

static const struct device *const timer = DEVICE_DT_GET(DT_CHILD(TIMER_NODE, counter));

PINCTRL_DT_DEFINE(DT_CHILD(TIMER_NODE, pwm));

/* A call of the driver is in progress. */
static volatile bool calling;

/* What the starts hand over; `handed` is the one of the last accepted start. */
static struct counter_alarm_cfg alarm_cfgs[2];
static struct counter_alarm_cfg *volatile handed;

static void alarm_callback(const struct device *dev, uint8_t chan_id, uint32_t ticks,
			   void *user_data)
{
	core_note(NOTE_WHOLE, user_data, -1);
}

static int32_t set_channel_alarm(uint8_t *data, uint32_t size)
{
	struct counter_alarm_cfg *cfg;
	int err;

	if (calling)
		return ADAPTER_NOT_MADE;
	calling = true;
	cfg = handed == &alarm_cfgs[0] ? &alarm_cfgs[1] : &alarm_cfgs[0];
	cfg->callback = alarm_callback;
	cfg->ticks = data[0];
	cfg->user_data = data;
	cfg->flags = 0;
	err = counter_set_channel_alarm(timer, ALARM_CHANNEL, cfg);
	if (err == 0)
		handed = cfg;
	calling = false;
	return err;
}

static int32_t cancel_channel_alarm(uint8_t *data, uint32_t size)
{
	int err;

	if (calling)
		return ADAPTER_NOT_MADE;
	calling = true;
	err = counter_cancel_channel_alarm(timer, ALARM_CHANNEL);
	if (err == 0)
		LL_TIM_OC_SetCompareCH3(TIM2, LL_TIM_GetCounter(TIM2));
	calling = false;
	return err;
}

const adapter_call adapter_calls[] = {
	set_channel_alarm,
	cancel_channel_alarm,
};
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	calling = false;
	handed = NULL;
}

int adapter_init(void)
{
	if (!device_is_ready(timer))
		return -1;
	LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH3, LL_TIM_OCMODE_PWM1);
	LL_TIM_OC_SetPolarity(TIM2, LL_TIM_CHANNEL_CH3, LL_TIM_OCPOLARITY_HIGH);
	LL_TIM_CC_EnableChannel(TIM2, LL_TIM_CHANNEL_CH3);
	if (pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(DT_CHILD(TIMER_NODE, pwm)),
				PINCTRL_STATE_DEFAULT))
		return -1;
	if (counter_start(timer))
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return hz == counter_get_frequency(timer) ? 0 : -1;
}
