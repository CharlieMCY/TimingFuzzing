/* Zephyr CAN, transmit: 0 can_send without waiting, 1 can_stop and can_start, which
 * abort the pending frames. CAN1 in loopback and listen-only mode: the pins stay
 * quiet. The callback names the request by its user data.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/can.h>

#include "adapter.h"

static const struct device *const dut = DEVICE_DT_GET(DT_NODELABEL(can1));

/* C: error 0, E: error below 0. */
static void on_sent(const struct device *dev, int error, void *user)
{
	bench_note(error == 0 ? 'C' : 'E', user, -1);
}

static int32_t send(uint8_t *data, uint32_t size)
{
	struct can_frame frame = { .id = 0x123, .dlc = size };

	memcpy(frame.data, data, size);
	return can_send(dut, &frame, K_NO_WAIT, on_sent, data);
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	int rc = can_stop(dut);

	return rc != 0 ? rc : can_start(dut);
}

const adapter_call adapter_calls[] = { send, stop };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

int adapter_init(void)
{
	return device_is_ready(dut) ? can_set_mode(dut, CAN_MODE_LOOPBACK | CAN_MODE_LISTENONLY) : -1;
}

int adapter_speed(uint32_t hz)
{
	int rc = can_stop(dut);

	if (rc != 0 && rc != -EALREADY) {
		return rc;
	}
	rc = can_set_bitrate(dut, hz);
	return rc != 0 ? rc : can_start(dut);
}
