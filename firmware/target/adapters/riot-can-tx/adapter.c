/*
 * Adapter of the CAN driver of RIOT for the STM32 (candev_stm32.h) on CAN1.
 *
 * Calls, on the device of CAN1:
 *   candev_driver_t.send   driver->send() with a frame filled from the buffer:
 *                          the standard identifier is the value of the data,
 *                          len the size, data the bytes of the buffer.
 *                          "mailbox id >= 0 if OK" becomes 0, "< 0 on error"
 *                          stays as it is.
 *   candev_driver_t.abort  driver->abort() with the frame of the latest send
 *                          of the same buffer in the round, otherwise with a
 *                          new frame filled from the buffer. Its return value,
 *                          "0 on OK" or "< 0 on error", as it is.
 *
 * Notifications, events of the event callback of the device:
 *   CANDEV_EVENT_TX_CONFIRMATION  the event CANDEV_EVENT_TX_CONFIRMATION
 *   CANDEV_EVENT_TX_ERROR         the event CANDEV_EVENT_TX_ERROR
 * core_note() gets the buffer of the send whose frame is the argument of the
 * event, otherwise 0, and -1. On CANDEV_EVENT_ISR, "driver needs its ISR
 * handled", the event callback calls the driver's isr().
 *
 * Calls not made: none. candev.h and candev_stm32.h restrict neither call to
 * a place.
 */

#include <stdint.h>
#include <string.h>

#include "can/device.h"
#include "container.h"
#include "periph/can.h"
#include "periph/gpio.h"

#include "adapter.h"

static const char note_tx_confirmation[] = "CANDEV_EVENT_TX_CONFIRMATION";
static const char note_tx_error[] = "CANDEV_EVENT_TX_ERROR";

#define CAN1_RX GPIO_PIN(PORT_B, 8)
#define CAN1_TX GPIO_PIN(PORT_B, 9)

static const can_conf_t can1_conf = {
	.can = CAN1,
	.rcc_mask = RCC_APB1ENR1_CAN1EN,
	.rx_pin = CAN1_RX,
	.tx_pin = CAN1_TX,
	.af = GPIO_AF9,
#if CANDEV_STM32_CHAN_NUMOF > 1
	.can_master = CAN1,
	.master_rcc_mask = RCC_APB1ENR1_CAN1EN,
	.first_filter = 0,
	.nb_filters = 14, /* the filter banks of CAN1 after reset */
#endif
	.tx_irqn = CAN1_TX_IRQn,
	.rx0_irqn = CAN1_RX0_IRQn,
	.rx1_irqn = CAN1_RX1_IRQn,
	.sce_irqn = CAN1_SCE_IRQn,
	.lbkm = 1,
};

static can_t can1;

/*
 * The frames that the calls of a round hand over, each with the buffer it is
 * filled from. A record is used again REQUESTS records later.
 */
#define REQUESTS 64

static struct request {
	const uint8_t *data;
	can_frame_t frame;
} requests[REQUESTS];
static unsigned int request_count;

/* The buffer of the request whose frame the driver names, or 0. */
static const uint8_t *request_data(const void *frame)
{
	unsigned int i;

	for (i = 0; i < REQUESTS; i++)
		if (frame == &requests[i].frame)
			return requests[i].data;
	return NULL;
}

static void on_event(candev_t *dev, candev_event_t event, void *arg)
{
	switch (event) {
	case CANDEV_EVENT_ISR:
		dev->driver->isr(dev);
		break;
	case CANDEV_EVENT_TX_CONFIRMATION:
		core_note(note_tx_confirmation, request_data(arg), -1);
		break;
	case CANDEV_EVENT_TX_ERROR:
		core_note(note_tx_error, request_data(arg), -1);
		break;
	default:
		break;
	}
}

/* A new record of this buffer. */
static can_frame_t *request_new(const uint8_t *data, uint32_t size)
{
	unsigned int n = __atomic_fetch_add(&request_count, 1, __ATOMIC_RELAXED);
	struct request *r = &requests[n % REQUESTS];

	r->data = data;
	r->frame = (can_frame_t){ .can_id = data[0], .len = size };
	memcpy(r->frame.data, data, size > CAN_MAX_DLEN ? CAN_MAX_DLEN : size);
	return &r->frame;
}

/* The latest record of this buffer, or a new one. */
static can_frame_t *request_of(const uint8_t *data, uint32_t size)
{
	unsigned int n = __atomic_load_n(&request_count, __ATOMIC_RELAXED);
	unsigned int i;

	for (i = 1; i <= n && i <= REQUESTS; i++)
		if (requests[(n - i) % REQUESTS].data == data)
			return &requests[(n - i) % REQUESTS].frame;
	return request_new(data, size);
}

static int32_t call_send(uint8_t *data, uint32_t size)
{
	candev_t *dev = &can1.candev;
	int res = dev->driver->send(dev, request_new(data, size));

	return res < 0 ? res : 0;
}

static int32_t call_abort(uint8_t *data, uint32_t size)
{
	candev_t *dev = &can1.candev;

	return dev->driver->abort(dev, request_of(data, size));
}

const adapter_call adapter_calls[] = {
	call_send,
	call_abort,
};

const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	memset(requests, 0, sizeof(requests));
	request_count = 0;
}

int adapter_init(void)
{
	candev_t *dev = &can1.candev;

	can_init(&can1, &can1_conf);
	dev->event_callback = on_event;
	if (dev->driver->init(dev) < 0)
		return -1;
	if (gpio_init(CAN1_RX, GPIO_IN_PU) < 0)
		return -1;
	gpio_init_af(CAN1_RX, GPIO_AF9);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	candev_t *dev = &can1.candev;
	const candev_driver_t *driver = dev->driver;
	struct can_bittiming_const limits;
	struct can_bittiming timing = {
		.bitrate = hz,
		.sample_point = CANDEV_STM32_DEFAULT_SPT,
	};
	uint32_t clock;

	if (driver->get(dev, CANOPT_CLOCK, &clock, sizeof(clock)) < 0)
		return -1;
	if (driver->get(dev, CANOPT_BITTIMING_CONST, &limits,
			sizeof(limits)) < 0)
		return -1;
	if (can_device_calc_bittiming(clock, &limits, &timing) < 0 ||
	    timing.bitrate != hz)
		return -1;
	if (driver->set(dev, CANOPT_BITTIMING, &timing, sizeof(timing)) < 0)
		return -1;
	return 0;
}
