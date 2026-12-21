/* CAN controller of RIOT (candev), sending: 0 send, 1 abort, both of candev_driver_t.
 * Device CAN1 in loopback mode, RX on PB8 and TX on PB9. C is
 * CANDEV_EVENT_TX_CONFIRMATION, E is CANDEV_EVENT_TX_ERROR, T is
 * CANDEV_EVENT_TIMEOUT_TX_CONF, O is any other event; C, E and T name the request by
 * its frame, and no event tells an amount. CANDEV_EVENT_ISR is not noted: for it the
 * adapter calls the function isr of the driver at once.
 *
 * Call 0 returns 0 if send returns the number of a mailbox, and a negative value as it
 * is. abort takes one frame: call 1 calls it for the frame of every request, in the
 * order of the calls, that send has accepted and that has neither had an event nor been
 * aborted. It returns 0 if one of these calls returned 0, else the value of the last
 * one. If there is no such request, it calls abort once for an empty frame of its own
 * and returns its value.
 *
 * Not made: nothing. The documentation forbids neither call at any moment or in any
 * place.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <can/device.h>
#include <periph/can.h>
#include <periph/gpio.h>

#include "adapter.h"

static can_t can;
static candev_t *const dev = &can.candev;

/* What belongs to a request, under its number. An event can come before send returns,
 * so the answer of send and the end of the request have a mark each.
 */
static struct request {
	can_frame_t frame;
	const uint8_t *data; /* the buffer that names the request */
	volatile bool accepted; /* send has returned the number of a mailbox */
	volatile bool over; /* the request has had an event or has been aborted */
} requests[ADAPTER_REQUESTS];

/* The requests in the order of their calls. A call can interrupt another one, so each
 * takes its place in one step; the place is empty until the request is stored there.
 */
static struct request *volatile order[ADAPTER_REQUESTS];
static atomic_uint places;

/* For the events whose argument is the frame of a request. */
static void note_frame(char letter, const void *frame)
{
	const uint8_t *data = NULL;

	for (unsigned i = 0; i < ADAPTER_REQUESTS; i++) {
		if (frame == &requests[i].frame) {
			requests[i].over = true;
			data = requests[i].data;
		}
	}
	bench_note(letter, data, -1);
}

static void on_event(candev_t *from, candev_event_t event, void *arg)
{
	switch (event) {
	case CANDEV_EVENT_ISR:
		from->driver->isr(from);
		break;
	case CANDEV_EVENT_TX_CONFIRMATION:
		note_frame('C', arg);
		break;
	case CANDEV_EVENT_TX_ERROR:
		note_frame('E', arg);
		break;
	case CANDEV_EVENT_TIMEOUT_TX_CONF:
		note_frame('T', arg);
		break;
	default:
		bench_note('O', NULL, -1);
		break;
	}
}

static int32_t send_frame(uint8_t *data, uint32_t size)
{
	struct request *request = &requests[bench_request(data)];
	int rc;

	/* One identifier for all: the mailboxes send in the order of the requests. */
	request->frame.can_id = 0x123;
	request->frame.len = size;
	memcpy(request->frame.data, data, size);
	request->data = data;
	order[atomic_fetch_add(&places, 1)] = request;

	rc = dev->driver->send(dev, &request->frame);
	if (rc < 0) {
		return rc;
	}
	request->accepted = true;
	return 0;
}

static int32_t abort_frames(uint8_t *data, uint32_t size)
{
	static const can_frame_t empty;
	const unsigned count = places; /* a call that interrupts this one comes after it */
	bool called = false;
	bool aborted = false;
	int rc = 0;

	(void)data;
	(void)size;

	for (unsigned i = 0; i < count; i++) {
		struct request *request = order[i];

		if (request == NULL || !request->accepted || request->over) {
			continue;
		}
		called = true;
		rc = dev->driver->abort(dev, &request->frame);
		if (rc == 0) {
			request->over = true;
			aborted = true;
		}
	}
	if (!called) {
		rc = dev->driver->abort(dev, &empty);
	}
	return aborted ? 0 : rc;
}

const adapter_call adapter_calls[] = { send_frame, abort_frames };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	for (unsigned i = 0; i < ADAPTER_REQUESTS; i++) {
		requests[i].data = NULL;
		requests[i].accepted = false;
		requests[i].over = false;
		order[i] = NULL;
	}
	places = 0;
}

int adapter_init(void)
{
	static const can_conf_t config = {
		.can = CAN1, .rcc_mask = RCC_APB1ENR1_CAN1EN,
		.can_master = CAN1, .master_rcc_mask = RCC_APB1ENR1_CAN1EN,
		.first_filter = 0, .nb_filters = 14,
		.rx_pin = GPIO_PIN(PORT_B, 8), .tx_pin = GPIO_PIN(PORT_B, 9), .af = GPIO_AF9,
		.tx_irqn = CAN1_TX_IRQn, .rx0_irqn = CAN1_RX0_IRQn,
		.rx1_irqn = CAN1_RX1_IRQn, .sce_irqn = CAN1_SCE_IRQn,
		.en_deep_sleep_wake_up = true, .abom = 1, .awum = 1,
		.txfp = 1, /* the mailboxes send in the order of the requests */
		.lbkm = 1, /* loopback mode */
	};

	can_init(&can, &config);
	dev->event_callback = on_event;

	/* Nothing drives PB8, and without a pull-up the controller does not start. The
	 * driver sets its pins without a pull, so both get one after it.
	 */
	if (gpio_init(GPIO_PIN(PORT_B, 8), GPIO_IN_PU) < 0 || dev->driver->init(dev) < 0) {
		return -1;
	}
	GPIOB->PUPDR |= GPIO_PUPDR_PUPD8_0 | GPIO_PUPDR_PUPD9_0;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	struct can_bittiming timing = { .bitrate = hz, .sample_point = CANDEV_STM32_DEFAULT_SPT };
	struct can_bittiming_const limits;
	canopt_state_t mode = CANOPT_STATE_LOOPBACK;
	uint32_t clock;

	/* The new bit timing takes the loopback mode away, so it is set again. */
	return dev->driver->get(dev, CANOPT_CLOCK, &clock, sizeof(clock)) > 0 &&
	       dev->driver->get(dev, CANOPT_BITTIMING_CONST, &limits, sizeof(limits)) > 0 &&
	       can_device_calc_bittiming(clock, &limits, &timing) == 0 && timing.bitrate == hz &&
	       dev->driver->set(dev, CANOPT_BITTIMING, &timing, sizeof(timing)) > 0 &&
	       dev->driver->set(dev, CANOPT_STATE, &mode, sizeof(mode)) == 0 ? 0 : -1;
}
