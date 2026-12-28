/*
 * Adapter of the CAN driver of Zephyr for CAN1 of the STM32L496 (bxCAN), in
 * loopback mode.
 *
 * can_send: can_send() with a data frame filled from the buffer: its standard
 * identifier is the value of the data, its DLC the size, its data bytes those
 * of the buffer. Timeout K_NO_WAIT, callback sent(), the buffer as user data.
 * The number is the status code that can_send() returns.
 *
 * can_stop: can_stop(), then can_start() if can_stop() has returned 0. The
 * number is the status code of can_stop() if it is not 0, else that of
 * can_start().
 *
 * "can_tx_callback_t == 0": sent() with error 0.
 * "can_tx_callback_t < 0": sent() with an error below 0.
 * Both name the request by its user data.
 *
 * Both calls are made in every place. The documentation forbids neither in
 * any place. Of can_send() it says that it waits for an empty TX mailbox up
 * to its timeout ("Timeout waiting for a empty TX mailbox or K_FOREVER"),
 * here K_NO_WAIT, and that it blocks if its callback is NULL ("If NULL, this
 * function is blocking"), which it is not here.
 */
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include "adapter.h"

static const char whole[] = "can_tx_callback_t == 0";
static const char cut[] = "can_tx_callback_t < 0";

static void sent(const struct device *dev, int error, void *user_data)
{
	if (error == 0)
		core_note(whole, user_data, -1);
	else if (error < 0)
		core_note(cut, user_data, -1);
}

static const struct device *const can = DEVICE_DT_GET(DT_NODELABEL(can1));

/* The frames of the starts of a round, used in turn. */
#define FRAMES 64

static struct can_frame frames[FRAMES];
static atomic_t starts;

static int32_t call_send(uint8_t *data, uint32_t size)
{
	unsigned long n = atomic_inc(&starts);
	struct can_frame *frame = &frames[n % FRAMES];

	/* A size that the frame cannot hold gives a DLC above CAN_MAX_DLC. */
	*frame = (struct can_frame){
		.id = data[0],
		.dlc = MIN(size, UINT8_MAX),
	};
	memcpy(frame->data, data, MIN(size, sizeof(frame->data)));
	return can_send(can, frame, K_NO_WAIT, sent, data);
}

static int32_t call_stop(uint8_t *data, uint32_t size)
{
	int ret = can_stop(can);

	if (ret != 0)
		return ret;
	return can_start(can);
}

const adapter_call adapter_calls[] = {
	call_send,
	call_stop,
};
const unsigned int adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	atomic_clear(&starts);
}

int adapter_init(void)
{
	if (!device_is_ready(can))
		return -1;
	if (can_set_mode(can, CAN_MODE_LOOPBACK) != 0)
		return -1;
	if (can_start(can) != 0)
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
