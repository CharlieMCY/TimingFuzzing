/* set() of CANOPT_BITTIMING on a device whose configuration asks for loopback mode or
 * for silent mode: the candev driver of the STM32 (cpu/stm32/periph/classiccan.c).
 *
 * Each run initialises the device, sets options, and prints the two mode bits of the
 * register CAN_BTR. A run in loopback mode then sends one frame and waits 3 ms: in
 * loopback mode the device receives what it sends and needs no second node.
 * Right is: the mode of the configuration is still there after the bit timing is set.
 */
#include <stdbool.h>
#include <string.h>

#include <can/device.h>
#include <irq.h>
#include <periph/can.h>
#include <periph/gpio.h>
#include <periph/uart.h>

#define DEMCR  (*(volatile uint32_t *)0xE000EDFCu) /* bit 24 switches the counter unit on */
#define CTRL   (*(volatile uint32_t *)0xE0001000u) /* bit 0 lets the cycle counter run */
#define CYCCNT (*(volatile uint32_t *)0xE0001004u)
#define NOTES  8u

#define CONFIG(...) { \
	.can = CAN1, .rcc_mask = RCC_APB1ENR1_CAN1EN, \
	.can_master = CAN1, .master_rcc_mask = RCC_APB1ENR1_CAN1EN, \
	.first_filter = 0, .nb_filters = 14, \
	.rx_pin = GPIO_PIN(PORT_B, 8), .tx_pin = GPIO_PIN(PORT_B, 9), .af = GPIO_AF9, \
	.tx_irqn = CAN1_TX_IRQn, .rx0_irqn = CAN1_RX0_IRQn, \
	.rx1_irqn = CAN1_RX1_IRQn, .sce_irqn = CAN1_SCE_IRQn, __VA_ARGS__ }

static const can_conf_t loopback = CONFIG(.lbkm = 1);
static const can_conf_t silent = CONFIG(.silm = 1);

static can_t can;
static candev_t *const dev = &can.candev;
static const can_frame_t frame = { .can_id = 0x123, .len = 1, .data = { 0xa1 } };
static volatile int pending; /* the driver has asked for its isr() */
static const char *volatile notes[NOTES];
static volatile unsigned count, more;

static void put(const char *text)
{
	uart_write(UART_DEV(0), (const uint8_t *)text, strlen(text));
}

static void note(const char *text)
{
	unsigned state = irq_disable();

	if (count < NOTES) {
		notes[count++] = text;
	}
	else {
		more = 1;
	}
	irq_restore(state);
}

static void on_event(candev_t *from, candev_event_t event, void *arg)
{
	(void)from;
	(void)arg;

	switch (event) {
	case CANDEV_EVENT_ISR:
		pending = 1;
		break;
	case CANDEV_EVENT_TX_CONFIRMATION:
		note("TX confirmation");
		break;
	case CANDEV_EVENT_RX_INDICATION:
		note("the frame is received");
		break;
	case CANDEV_EVENT_TX_ERROR:
		note("TX error");
		break;
	case CANDEV_EVENT_ERROR_WARNING:
		note("error warning");
		break;
	case CANDEV_EVENT_ERROR_PASSIVE:
		note("error passive");
		break;
	case CANDEV_EVENT_BUS_OFF:
		note("bus off");
		break;
	default:
		note("another event");
		break;
	}
}

/* Waits, and calls isr() of the driver from the thread when the driver asks for it,
 * as the CAN stack of RIOT does.
 */
static void serve(uint32_t cycles)
{
	uint32_t from = CYCCNT;

	while (CYCCNT - from < cycles) {
		if (pending) {
			pending = 0;
			dev->driver->isr(dev);
		}
	}
}

/* One run: the controller is reset, then init() with this configuration; if asked, set() of CANOPT_BITTIMING with
 * the bit timing that get() returns, so nothing changes in it; if asked, set() of
 * CANOPT_STATE to loopback mode; then the mode bits, and what one frame leads to.
 */
static void run(const char *title, const can_conf_t *config, bool timing, bool state, bool send)
{
	static const struct can_filter all = { .can_id = 0, .can_mask = 0 };
	struct can_bittiming now;
	canopt_state_t mode = CANOPT_STATE_LOOPBACK;

	count = 0;
	more = 0;
	RCC->APB1ENR1 |= RCC_APB1ENR1_CAN1EN; /* the controller as it is after a reset of the chip */
	RCC->APB1RSTR1 |= RCC_APB1RSTR1_CAN1RST;
	RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_CAN1RST;
	can_init(&can, config);
	dev->event_callback = on_event;
	gpio_init(GPIO_PIN(PORT_B, 8), GPIO_IN_PU); /* my board has no transceiver: nothing drives the RX pin */
	if (dev->driver->init(dev) < 0) {
		note("init() fails");
	}
	dev->driver->set_filter(dev, &all);
	if (timing && (dev->driver->get(dev, CANOPT_BITTIMING, &now, sizeof(now)) < 0 ||
		       dev->driver->set(dev, CANOPT_BITTIMING, &now, sizeof(now)) < 0)) {
		note("CANOPT_BITTIMING fails");
	}
	if (state && dev->driver->set(dev, CANOPT_STATE, &mode, sizeof(mode)) < 0) {
		note("CANOPT_STATE fails");
	}
	put(title);
	put(CAN1->BTR & CAN_BTR_LBKM ? ": LBKM 1" : ": LBKM 0");
	put(CAN1->BTR & CAN_BTR_SILM ? ", SILM 1" : ", SILM 0");
	if (send) {
		if (dev->driver->send(dev, &frame) < 0) {
			note("send() fails");
		}
		serve(240000); /* 3 ms; the frame takes about 0.13 ms at 500 kbit/s */
		put("; after send(): ");
		for (unsigned i = 0; i < count; i++) {
			put(i ? ", " : "");
			put(notes[i]);
		}
		put(count == 0 ? "nothing" : more ? ", and more" : "");
	}
	put("\n");
}

int main(void)
{
	uart_init(UART_DEV(0), 115200, NULL, NULL);
	DEMCR |= 1u << 24;
	CYCCNT = 0;
	CTRL |= 1u;
	put("\n\n"); /* an empty line after whatever the console pin has shown while the chip started */
	put("configuration with lbkm = 1\n");
	run("init()", &loopback, false, false, true);
	run("init(), set(CANOPT_BITTIMING)", &loopback, true, false, true);
	run("init(), set(CANOPT_BITTIMING), set(CANOPT_STATE) to loopback", &loopback, true, true, true);
	put("configuration with silm = 1\n");
	run("init()", &silent, false, false, false);
	run("init(), set(CANOPT_BITTIMING)", &silent, true, false, false);
	put("done\n");
	return 0;
}
