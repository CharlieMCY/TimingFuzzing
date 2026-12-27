/*
 * Adapter of the CAN controller driver of Zephyr: CAN1 in loopback mode.
 *
 * Calls, in the order of the contract. Each returns a status code, and that
 * code is the number.
 *   can_send  can_send() with a data frame whose standard (11-bit) identifier
 *             is the value of the data and whose data bytes are the data
 *             units of the request; the timeout K_NO_WAIT, so that the call
 *             does not wait for an empty TX mailbox; tx_callback(); and the
 *             buffer of the request as the user data.
 *   can_stop  can_stop().
 *
 * Notifications, both from tx_callback(), the can_tx_callback_t given to
 * can_send(). Each passes on the buffer of the request, its user data, and
 * no number of data units.
 *   "can_tx_callback_t == 0"  the callback with the error 0.
 *   "can_tx_callback_t < 0"   the callback with a negative error.
 *
 * Both calls are made everywhere: the documentation forbids neither in the
 * main program, with interrupts masked or in a callback.
 */
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const char TX_CALLBACK_ZERO[] = "can_tx_callback_t == 0";
static const char TX_CALLBACK_NEGATIVE[] = "can_tx_callback_t < 0";

static const struct device *const can = DEVICE_DT_GET(DT_NODELABEL(can1));

/*
 * The frames of the starts, in turn: a request keeps its frame while the
 * round makes FRAMES - 1 further starts.
 */
#define FRAMES 64
static struct can_frame frames[FRAMES];
static atomic_t starts;

static void tx_callback(const struct device *dev, int error, void *user_data)
{
	if (error == 0)
		core_note(TX_CALLBACK_ZERO, user_data, -1);
	else if (error < 0)
		core_note(TX_CALLBACK_NEGATIVE, user_data, -1);
}

static int32_t call_can_send(uint8_t *data, uint32_t size)
{
	struct can_frame *frame = &frames[(uint32_t)atomic_inc(&starts) % FRAMES];

	/* can_bytes_to_dlc() takes at most 255 bytes. */
	*frame = (struct can_frame){
		.id = data[0],
		.dlc = can_bytes_to_dlc(MIN(size, UINT8_MAX)),
	};
	memcpy(frame->data, data, MIN(size, sizeof(frame->data)));
	return can_send(can, frame, K_NO_WAIT, tx_callback, data);
}

static int32_t call_can_stop(uint8_t *data, uint32_t size)
{
	return can_stop(can);
}

const adapter_call adapter_calls[] = {
	call_can_send,
	call_can_stop,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	atomic_clear(&starts);
	/* A stop leaves the controller stopped: each round begins started. */
	can_start(can);
}

int adapter_init(void)
{
	if (!device_is_ready(can) || can_set_mode(can, CAN_MODE_LOOPBACK) != 0 ||
	    can_start(can) != 0)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	int ret = can_stop(can);

	if (ret != 0 && ret != -EALREADY)
		return -1;
	ret = can_set_bitrate(can, hz);
	if (can_start(can) != 0 || ret != 0)
		return -1;
	return 0;
}
