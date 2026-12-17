/* Zephyr counter, single shot alarm: 0 counter_set_channel_alarm, relative,
 * 1 counter_cancel_channel_alarm. TIM2 channel 0 at 1 MHz; a data unit is 4 ticks.
 * The callback names the request by its user data.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/counter.h>

#include "adapter.h"

#define UNIT 4u /* ticks */

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(dut));

static void on_alarm(const struct device *dev, uint8_t channel, uint32_t ticks, void *user)
{
	bench_note('C', user, -1);
}

static int32_t set(uint8_t *data, uint32_t size)
{
	const struct counter_alarm_cfg alarm = { .callback = on_alarm, .ticks = UNIT * size, .user_data = data };

	return counter_set_channel_alarm(dut, 0, &alarm);
}

static int32_t cancel(uint8_t *data, uint32_t size)
{
	return counter_cancel_channel_alarm(dut, 0);
}

const adapter_call adapter_calls[] = { set, cancel };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	return device_is_ready(dut) ? counter_start(dut) : -1;
}

int adapter_speed(uint32_t hz)
{
	return counter_get_frequency(dut) == hz ? 0 : -1;
}
