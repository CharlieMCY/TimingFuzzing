/* abort() of a frame that is being sent, and send() of the next frame right after it:
 * the candev driver of the STM32 (cpu/stm32/periph/classiccan.c), in loopback mode.
 *
 * Each run sends frame a, aborts it after a delay and sends frame b. In loopback mode
 * the device receives what it sends, so the program sees which frames were on the bus.
 * Right is: b is on the bus once, and its TX confirmation comes after that.
 */
#include <string.h>

#include <can/device.h>
#include <periph/can.h>
#include <periph/gpio.h>
#include <periph/uart.h>

static void put(const char *text)
{
	uart_write(UART_DEV(0), (const uint8_t *)text, strlen(text));
}

#include "sweep.h"

static can_t can;
static candev_t *const dev = &can.candev;
static const can_frame_t a = { .can_id = 0x123, .len = 4, .data = { 0xa1, 0xa2, 0xa3, 0xa4 } };
static const can_frame_t b = { .can_id = 0x123, .len = 1, .data = { 0xb1 } };
static volatile int pending; /* the driver has asked for its isr() */

static void on_event(candev_t *from, candev_event_t event, void *arg)
{
	const can_frame_t *frame = arg;

	(void)from;

	switch (event) {
	case CANDEV_EVENT_ISR:
		pending = 1;
		break;
	case CANDEV_EVENT_TX_CONFIRMATION:
		note(frame == &a ? "TX confirmation for a" : "TX confirmation for b");
		break;
	case CANDEV_EVENT_RX_INDICATION:
		note(frame->len == a.len && memcmp(frame->data, a.data, a.len) == 0 ? "a is on the bus" :
		     frame->len == b.len && memcmp(frame->data, b.data, b.len) == 0 ? "b is on the bus" :
		     "a frame that is neither a nor b is on the bus");
		break;
	default:
		note("another event");
		break;
	}
}

/* Waits, and calls isr() of the driver from the thread when the driver asks for it,
 * as the CAN stack of RIOT does.
 */
static void serve(uint32_t count)
{
	uint32_t from = cycles();

	while (cycles() - from < count) {
		if (pending) {
			pending = 0;
			dev->driver->isr(dev);
		}
	}
}

static void init(void) /* CAN1 in loopback mode at 1 Mbit/s, RX on PB8, TX on PB9 */
{
	static const can_conf_t config = {
		.can = CAN1, .rcc_mask = RCC_APB1ENR1_CAN1EN,
		.can_master = CAN1, .master_rcc_mask = RCC_APB1ENR1_CAN1EN,
		.first_filter = 0, .nb_filters = 14,
		.rx_pin = GPIO_PIN(PORT_B, 8), .tx_pin = GPIO_PIN(PORT_B, 9), .af = GPIO_AF9,
		.tx_irqn = CAN1_TX_IRQn, .rx0_irqn = CAN1_RX0_IRQn,
		.rx1_irqn = CAN1_RX1_IRQn, .sce_irqn = CAN1_SCE_IRQn,
		.en_deep_sleep_wake_up = true, .abom = 1, .awum = 1, .txfp = 1, .lbkm = 1,
	};
	static const struct can_filter all = { .can_id = 0, .can_mask = 0 };
	struct can_bittiming timing = { .bitrate = 1000000, .sample_point = CANDEV_STM32_DEFAULT_SPT };
	struct can_bittiming_const limits;
	canopt_state_t mode = CANOPT_STATE_LOOPBACK;
	uint32_t clock;

	can_init(&can, &config);
	dev->event_callback = on_event;
	gpio_init(GPIO_PIN(PORT_B, 8), GPIO_IN_PU); /* nothing drives the RX pin */
	dev->driver->init(dev);
	dev->driver->get(dev, CANOPT_CLOCK, &clock, sizeof(clock));
	dev->driver->get(dev, CANOPT_BITTIMING_CONST, &limits, sizeof(limits));
	can_device_calc_bittiming(clock, &limits, &timing);
	dev->driver->set(dev, CANOPT_BITTIMING, &timing, sizeof(timing));
	dev->driver->set(dev, CANOPT_STATE, &mode, sizeof(mode));
	dev->driver->set_filter(dev, &all);
}

int main(void)
{
	uart_init(UART_DEV(0), 115200, NULL, NULL);
	sweep_init();
	put("send(a), abort(a) after a delay in CPU cycles (80 MHz), then send(b) at once\n");
	for (uint32_t delay = 0; delay <= 8000; delay += 20) {
		init();
		run_begin();
		if (dev->driver->send(dev, &a) < 0) {
			note("send(a) fails");
		}
		serve(delay);
		if (dev->driver->abort(dev, &a) != 0) {
			note("abort(a) fails");
		}
		if (dev->driver->send(dev, &b) < 0) {
			note("send(b) fails");
		}
		serve(240000); /* 3 ms: both frames have ended */
		run_end(delay);
	}
	sweep_done();
	return 0;
}
