/* CAN of Zephyr: 0 can_send with K_NO_WAIT, 1 can_stop and, if that returned 0,
 * can_start. Device DEVICE_DT_GET(DT_NODELABEL(can1)): CAN1 in CAN_MODE_LOOPBACK, RX on
 * PB8 and TX on PB9. C is the callback of can_send with an error of 0, E the callback
 * with an error below 0; both name the request, neither tells an amount. Call 0 returns
 * the return value of can_send; call 1 returns that of can_stop if it is not 0, else
 * that of can_start.
 *
 * Not made: nothing is left out. The documentation forbids neither call at any moment
 * or in any place, and it names no other function for a callback or for masked
 * interrupts.
 */
#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const struct device *const can = DEVICE_DT_GET(DT_NODELABEL(can1));

/* The frame of each request. It stays as it is until the request has ended. */
static struct can_frame frames[ADAPTER_REQUESTS];

/* "The lower the CAN-ID, the higher the priority": each call takes the next higher
 * identifier, so that waiting frames leave in the order of their calls. It is atomic
 * because a call can interrupt another one.
 */
static atomic_t next_id;

static void on_sent(const struct device *dev, int error, void *user_data)
{
	bench_note(error == 0 ? 'C' : 'E', user_data, -1);
}

static int32_t send_frame(uint8_t *data, uint32_t size)
{
	uint32_t id = atomic_inc(&next_id);
	struct can_frame *frame = &frames[bench_request(data)];

	frame->id = id;
	frame->dlc = MIN(size, UINT8_MAX); /* the driver answers to one over CAN_MAX_DLC */
	frame->flags = 0; /* a data frame with a standard identifier */
	memcpy(frame->data, data, MIN(size, sizeof(frame->data)));
	return can_send(can, frame, K_NO_WAIT, on_sent, data);
}

static int32_t restart(uint8_t *data, uint32_t size)
{
	int rc = can_stop(can);

	if (rc != 0) {
		return rc;
	}
	return can_start(can);
}

const adapter_call adapter_calls[] = { send_frame, restart };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	memset(frames, 0, sizeof(frames));
	atomic_clear(&next_id);
}

int adapter_init(void)
{
	if (!device_is_ready(can)) {
		return -1;
	}
	if (can_set_mode(can, CAN_MODE_LOOPBACK) != 0) {
		return -1;
	}
	return can_start(can) == 0 ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	int rc = can_stop(can);

	if (rc != 0 && rc != -EALREADY) {
		return -1;
	}
	if (can_set_bitrate(can, hz) != 0) {
		return -1;
	}
	return can_start(can) == 0 ? 0 : -1;
}
