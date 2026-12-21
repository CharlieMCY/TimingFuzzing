# Set-up: riot-can-tx

| | |
|---|---|
| Calls | 0 `send`, for which the adapter returns 0 if the driver returns the number of a mailbox, and a negative value as it is. 1 `abort`, which takes one frame: the adapter calls it for the frame of every request, in the order of the calls, that `send` has accepted and that has neither had an event nor been aborted. It returns 0 if one of these calls returned 0, else the value of the last one. If there is no such request, it calls `abort` once for an empty frame of its own and returns its value |
| Letters | C `CANDEV_EVENT_TX_CONFIRMATION`, E `CANDEV_EVENT_TX_ERROR`, T `CANDEV_EVENT_TIMEOUT_TX_CONF`, whose argument is the frame, O any other event but `CANDEV_EVENT_ISR`. For `CANDEV_EVENT_ISR` the adapter calls the function `isr` of the driver at once, as the program `tests/drivers/candev` of RIOT does, and notes nothing |
| Device | CAN1, RX on PB8 and TX on PB9. Headers `can/device.h`, `container.h`, `periph/can.h` |
| Settings | Data frames (`can_frame_t`: `can_id`, `len`, `data`) with standard identifiers; a data unit is a byte |
| Clock rate | The bit rate, by the second piece of code below |

`adapter_init` sets up the driver like this, gives the device its `event_callback` and calls the function `init` of the driver. Nothing drives PB8, and the driver sets its pins without a pull. Without a pull-up the controller does not start, so `adapter_init` gives PB8 one before it calls `init` (`gpio_init(GPIO_PIN(PORT_B, 8), GPIO_IN_PU)`), and PB8 and PB9 one after it.

```c
static can_t can;
static candev_t *const dev = &can.candev;

	static const can_conf_t config = {
		.can = CAN1, .rcc_mask = RCC_APB1ENR1_CAN1EN,
		.can_master = CAN1, .master_rcc_mask = RCC_APB1ENR1_CAN1EN, .first_filter = 0, .nb_filters = 14,
		.rx_pin = GPIO_PIN(PORT_B, 8), .tx_pin = GPIO_PIN(PORT_B, 9), .af = GPIO_AF9,
		.tx_irqn = CAN1_TX_IRQn, .rx0_irqn = CAN1_RX0_IRQn, .rx1_irqn = CAN1_RX1_IRQn, .sce_irqn = CAN1_SCE_IRQn,
		.en_deep_sleep_wake_up = true, .abom = 1, .awum = 1,
		.txfp = 1, /* the mailboxes send in the order of the requests */
		.lbkm = 1, /* loopback mode */
	};

	can_init(&can, &config);

	GPIOB->PUPDR |= GPIO_PUPDR_PUPD8_0 | GPIO_PUPDR_PUPD9_0;
```

`adapter_speed` is this; the new bit timing takes the loopback mode away, so it is set again:

```c
	struct can_bittiming timing = { .bitrate = hz, .sample_point = CANDEV_STM32_DEFAULT_SPT };
	struct can_bittiming_const limits;
	canopt_state_t mode = CANOPT_STATE_LOOPBACK;
	uint32_t clock;

	return dev->driver->get(dev, CANOPT_CLOCK, &clock, sizeof(clock)) > 0 &&
	       dev->driver->get(dev, CANOPT_BITTIMING_CONST, &limits, sizeof(limits)) > 0 &&
	       can_device_calc_bittiming(clock, &limits, &timing) == 0 && timing.bitrate == hz &&
	       dev->driver->set(dev, CANOPT_BITTIMING, &timing, sizeof(timing)) > 0 &&
	       dev->driver->set(dev, CANOPT_STATE, &mode, sizeof(mode)) == 0 ? 0 : -1;
```
