/* Counter of Zephyr: 0 counter_set_channel_alarm, 1 counter_cancel_channel_alarm, both on
 * channel 2 of the device "dut", which is TIM2 and counts at 1 MHz. The time of an alarm
 * is relative, 4 ticks for each data unit. C is the callback of the alarm; its user data
 * names the request, and it tells no amount. Each call returns the return value of the
 * driver.
 *
 * Not made: a call while another call of the driver runs. "API is not thread safe."
 */
#include <stdbool.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/counter.h>

#include <stm32_ll_bus.h>
#include <stm32_ll_gpio.h>
#include <stm32_ll_tim.h>

#include "adapter.h"

#define ALARM_CHANNEL 2
#define TICKS_PER_UNIT 4u

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(dut));

static struct counter_alarm_cfg alarms[ADAPTER_REQUESTS]; /* handed to the driver */
static volatile bool running; /* a call of the driver runs */

static void on_alarm(const struct device *dev, uint8_t chan_id, uint32_t ticks,
		     void *user_data)
{
	bench_note('C', user_data, -1);
}

static int32_t set_alarm(uint8_t *data, uint32_t size)
{
	struct counter_alarm_cfg *alarm = &alarms[bench_request(data)];
	int rc;

	if (running) {
		return REFUSED;
	}
	*alarm = (struct counter_alarm_cfg){
		.callback = on_alarm,
		.ticks = TICKS_PER_UNIT * size,
		.user_data = data,
		.flags = 0, /* relative */
	};
	running = true;
	rc = counter_set_channel_alarm(dut, ALARM_CHANNEL, alarm);
	running = false;
	return rc;
}

static int32_t cancel_alarm(uint8_t *data, uint32_t size)
{
	int rc;

	if (running) {
		return REFUSED;
	}
	running = true;
	rc = counter_cancel_channel_alarm(dut, ALARM_CHANNEL);
	running = false;
	return rc;
}

const adapter_call adapter_calls[] = { set_alarm, cancel_alarm };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	memset(alarms, 0, sizeof(alarms));
	running = false;
}

int adapter_init(void)
{
	if (!device_is_ready(dut)) {
		return -1;
	}

	/* PB10 is the output of the channel: high while the counter is below the time of
	 * the alarm.
	 */
	LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
	LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM2);
	LL_TIM_OC_SetMode(TIM2, LL_TIM_CHANNEL_CH3, LL_TIM_OCMODE_PWM1);
	LL_TIM_CC_EnableChannel(TIM2, LL_TIM_CHANNEL_CH3);
	LL_GPIO_SetAFPin_8_15(GPIOB, LL_GPIO_PIN_10, LL_GPIO_AF_1);
	LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_10, LL_GPIO_MODE_ALTERNATE);

	return counter_start(dut) == 0 ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	return counter_get_frequency(dut) == hz ? 0 : -1;
}
