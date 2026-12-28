/* Adapter of the CAN driver of ChibiOS for CAN1 in loopback mode.
 *
 * canTransmitTimeout: canTransmitTimeout(&CAND1, CAN_ANY_MAILBOX, &frame,
 * TIME_INFINITE), where frame is a data frame with the value of the data as
 * its standard identifier, `size` as its data length and the bytes of the
 * buffer as its data. The msg_t that it returns is the number.
 *
 * canTryAbortX: canTryAbortX(&CAND1, mailbox) for the mailboxes 1, 2 and 3.
 * It returns nothing: the number is 0.
 *
 * txempty_cb: the callback txempty_cb of CAND1, once for each transmit
 * mailbox whose bit is set in the lower or the upper 16 bits of its flags,
 * and at least once.
 * txempty_event: the event source txempty_event, which the driver has only if
 * CAN_ENFORCE_USE_CALLBACKS is FALSE; the halconf.h of the bench sets it TRUE,
 * and the driver calls txempty_cb in its place.
 *
 * canTransmitTimeout is not made in a callback, which runs in the interrupt
 * of CAN1, or with interrupts masked, since it can block: "The specified
 * frame is queued for transmission, if the hardware queue is full then the
 * invoking thread is queued."
 */
#include <string.h>

#include "hal.h"
#include "adapter.h"

static const char name_txempty_cb[] = "txempty_cb";

static void on_txempty(CANDriver *canp, uint32_t flags)
{
	unsigned int named = 0;
	canmbx_t mailbox;

	(void)canp;
	for (mailbox = 1; mailbox <= CAN_TX_MAILBOXES; mailbox++) {
		uint32_t mask = CAN_MAILBOX_TO_MASK(mailbox);

		if (flags & (mask | mask << 16))
			named++;
	}
	for (; named > 1; named--)
		core_also(name_txempty_cb, 0, -1);
	core_note(name_txempty_cb, 0, -1);
}

static bool in_interrupt_or_masked(void)
{
	return __get_IPSR() != 0U || __get_PRIMASK() != 0U ||
	       __get_BASEPRI() != 0U;
}

static CANTxFrame frame;

static int32_t transmit_timeout(uint8_t *data, uint32_t size)
{
	if (in_interrupt_or_masked())
		return ADAPTER_NOT_MADE;
	frame = (CANTxFrame){
		.DLC = size,
		.RTR = CAN_RTR_DATA,
		.IDE = CAN_IDE_STD,
		.SID = data[0],
	};
	memcpy(frame.data8, data, sizeof(frame.data8));
	return canTransmitTimeout(&CAND1, CAN_ANY_MAILBOX, &frame,
				  TIME_INFINITE);
}

static int32_t try_abort(uint8_t *data, uint32_t size)
{
	canmbx_t mailbox;

	(void)data;
	(void)size;
	for (mailbox = 1; mailbox <= CAN_TX_MAILBOXES; mailbox++)
		canTryAbortX(&CAND1, mailbox);
	return 0;
}

const adapter_call adapter_calls[] = {
	transmit_timeout,
	try_abort,
};
const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

static CANConfig config = {
	.mcr = CAN_MCR_TXFP,
};

int adapter_init(void)
{
	/* Lets pass only a remote frame of the extended identifier 0x1FFFFFFF. */
	static const CANFilter none = {
		.filter = 0,
		.mode = 1,
		.scale = 1,
		.assignment = 0,
		.register1 = 0xFFFFFFFFU,
		.register2 = 0xFFFFFFFFU,
	};

	palSetPadMode(GPIOB, 8, PAL_MODE_ALTERNATE(9) | PAL_STM32_PUPDR_PULLUP);
	palSetPadMode(GPIOB, 9, PAL_MODE_ALTERNATE(9) | PAL_STM32_PUPDR_PULLUP);
	canSTM32SetFilters(&CAND1, STM32_CAN_MAX_FILTERS, 1, &none);
	CAND1.txempty_cb = on_txempty;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	uint32_t quanta, prescaler, tseg2;

	if (hz == 0)
		return -1;
	/* 8 to 25 time quanta a bit, the sample point near 7/8 of it. */
	for (quanta = 25; quanta >= 8; quanta--) {
		if (STM32_PCLK1 % quanta != 0 || STM32_PCLK1 / quanta % hz != 0)
			continue;
		prescaler = STM32_PCLK1 / quanta / hz;
		if (prescaler > 1024)
			continue;
		tseg2 = (quanta + 4) / 8;
		if (quanta - 1 - tseg2 > 16)
			tseg2 = quanta - 17;
		canStop(&CAND1);
		config.btr = CAN_BTR_LBKM | CAN_BTR_SJW(0) |
			     CAN_BTR_TS2(tseg2 - 1) |
			     CAN_BTR_TS1(quanta - 2 - tseg2) |
			     CAN_BTR_BRP(prescaler - 1);
		return canStart(&CAND1, &config) == MSG_OK ? 0 : -1;
	}
	return -1;
}
