/* Adapter of RIOT's driver of the CAN controller of the STM32 (candev_stm32)
 * for CAN1, which sends on PB9 and receives on PB8, in loopback mode.
 *
 * Calls:
 * - candev_driver_t.send: send() of the driver interface, with a data frame
 *   whose identifier of 11 bits is the value of the data of the request and
 *   whose data bytes are the `size` bytes of the buffer. A mailbox id >= 0
 *   becomes 0, a number < 0 is passed on as it is.
 * - candev_driver_t.abort: abort() of the driver interface, made with the
 *   frame of each open request in the order of their starts. It passes on 0
 *   if one of these calls has returned 0, else the number that the last one
 *   has returned. With no open request, it is made once with a frame of its
 *   own and passes on what this call returns.
 *
 * Notifications, events of the event callback; the request is the one whose
 * frame is the argument of the event:
 * - CANDEV_EVENT_TX_CONFIRMATION: the event CANDEV_EVENT_TX_CONFIRMATION.
 * - CANDEV_EVENT_TX_ERROR: the event CANDEV_EVENT_TX_ERROR.
 * The callback hands the event CANDEV_EVENT_ISR to isr() of the driver
 * interface, which gives the other events.
 *
 * Both calls are made in every place: the documentation forbids neither of
 * them anywhere and says of neither that it can block.
 */
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

#include "can/device.h"
#include "container.h"
#include "periph/can.h"
#include "periph/gpio.h"

#include "adapter.h"

static const char tx_confirmation[] = "CANDEV_EVENT_TX_CONFIRMATION";
static const char tx_error[] = "CANDEV_EVENT_TX_ERROR";

static const can_conf_t conf = {
	.can = CAN1,
	.rcc_mask = RCC_APB1ENR1_CAN1EN,
	.rx_pin = GPIO_PIN(PORT_B, 8),
	.tx_pin = GPIO_PIN(PORT_B, 9),
	.af = GPIO_AF9,
	.can_master = CAN1,
	.master_rcc_mask = RCC_APB1ENR1_CAN1EN,
	.nb_filters = CAN_STM32_NB_FILTER,
	.tx_irqn = CAN1_TX_IRQn,
	.rx0_irqn = CAN1_RX0_IRQn,
	.rx1_irqn = CAN1_RX1_IRQn,
	.sce_irqn = CAN1_SCE_IRQn,
	.lbkm = 1,
};

static can_t can1;

/* The requests of the round, by the number of their start from 1 on. */
#define REQUESTS 64

static struct request {
	can_frame_t frame;
	uint8_t *data;
	uint32_t start;		/* 0 once the request has ended */
} requests[REQUESTS];
static atomic_uint starts;

static struct request *request_of(const void *frame)
{
	uintptr_t i = ((uintptr_t)frame - (uintptr_t)&requests[0].frame) /
		      sizeof(requests[0]);

	if (i < REQUESTS && &requests[i].frame == frame)
		return &requests[i];
	return NULL;
}

/* The buffer of the request whose frame `frame` is, which has ended. */
static void *ended(const void *frame)
{
	struct request *r = request_of(frame);

	if (!r)
		return NULL;
	r->start = 0;
	return r->data;
}

/* The loopback mode, which setting the bit timing takes away. */
static void loopback(void)
{
	conf.can->MCR |= CAN_MCR_INRQ;
	while (!(conf.can->MSR & CAN_MSR_INAK))
		;
	conf.can->BTR |= CAN_BTR_LBKM;
	conf.can->MCR &= ~CAN_MCR_INRQ;
	while (conf.can->MSR & CAN_MSR_INAK)
		;
}

static void event_cb(candev_t *dev, candev_event_t event, void *arg)
{
	switch (event) {
	case CANDEV_EVENT_ISR:
		dev->driver->isr(dev);
		break;
	case CANDEV_EVENT_TX_CONFIRMATION:
		core_note(tx_confirmation, ended(arg), -1);
		break;
	case CANDEV_EVENT_TX_ERROR:
		core_note(tx_error, ended(arg), -1);
		break;
	default:
		break;
	}
}

static int32_t call_send(uint8_t *data, uint32_t size)
{
	uint32_t n = atomic_fetch_add(&starts, 1) + 1;
	struct request *r = &requests[(n - 1) % REQUESTS];
	int ret;

	r->frame = (can_frame_t){ .can_id = data[0], .len = size };
	memcpy(r->frame.data, data,
	       size < sizeof(r->frame.data) ? size : sizeof(r->frame.data));
	r->data = data;
	r->start = n;
	ret = can1.candev.driver->send(&can1.candev, &r->frame);
	if (ret < 0) {
		r->start = 0;
		return ret;
	}
	return 0;
}

static int32_t call_abort(uint8_t *data, uint32_t size)
{
	static const can_frame_t own;
	uint32_t last = atomic_load(&starts);
	uint32_t n = last > REQUESTS ? last - REQUESTS + 1 : 1;
	int ret = 0, made = 0, stopped = 0;

	(void)data;
	(void)size;
	for (; n <= last; n++) {
		struct request *r = &requests[(n - 1) % REQUESTS];

		if (r->start != n)
			continue;
		made = 1;
		ret = can1.candev.driver->abort(&can1.candev, &r->frame);
		if (!ret) {
			stopped = 1;
			if (r->start == n)
				r->start = 0;
		}
	}
	if (!made)
		return can1.candev.driver->abort(&can1.candev, &own);
	return stopped ? 0 : ret;
}

const adapter_call adapter_calls[] = {
	call_send,
	call_abort,
};
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

void adapter_round(void)
{
	struct request *r;

	for (r = requests; r < requests + REQUESTS; r++) {
		r->data = NULL;
		r->start = 0;
	}
	atomic_store(&starts, 0);
}

int adapter_init(void)
{
	can_init(&can1, &conf);
	can1.candev.event_callback = event_cb;
	gpio_init(conf.rx_pin, GPIO_IN_PU);
	if (can1.candev.driver->init(&can1.candev) < 0)
		return -1;
	gpio_init(conf.rx_pin, GPIO_IN_PU);
	gpio_init_af(conf.rx_pin, conf.af);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	candev_t *dev = &can1.candev;
	struct can_bittiming_const limits;
	struct can_bittiming timing = {
		.bitrate = hz,
		.sample_point = CANDEV_STM32_DEFAULT_SPT,
	};
	uint32_t clock;

	if (dev->driver->get(dev, CANOPT_CLOCK, &clock, sizeof(clock)) < 0 ||
	    dev->driver->get(dev, CANOPT_BITTIMING_CONST, &limits,
			     sizeof(limits)) < 0 ||
	    can_device_calc_bittiming(clock, &limits, &timing) < 0 ||
	    dev->driver->set(dev, CANOPT_BITTIMING, &timing,
			     sizeof(timing)) < 0)
		return -1;
	loopback();
	return 0;
}
