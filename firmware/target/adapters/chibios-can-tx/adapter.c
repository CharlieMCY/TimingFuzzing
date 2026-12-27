/* Adapter of the CAN driver of ChibiOS on CAN1, in loopback mode, with its
 * transmit line on PB9 and its receive line on PB8.
 *
 * Calls:
 * canTransmitTimeout: canTransmitTimeout(&CAND1, CAN_ANY_MAILBOX, frame,
 *	TIME_IMMEDIATE), "immediate timeout". The frame is a data frame with
 *	an identifier of 11 bits, the value of the data, and the size bytes of
 *	the buffer. The number is the msg_t that it returns: MSG_OK 0,
 *	MSG_TIMEOUT -2.
 *	In a callback of the driver and with interrupts masked the call is
 *	canTryTransmitI(&CAND1, CAN_ANY_MAILBOX, frame) with the same frame:
 *	canTransmitTimeout() is marked @api, "Normal API, this function can be
 *	invoked by regular system threads but not from within a lock zone",
 *	and canTryTransmitI() @iclass, "this function can be invoked from
 *	within a system lock zone by both threads and interrupt handlers".
 *	The number is the bool that it returns: false ("Frame transmitted") 0,
 *	true ("Mailbox full") 1.
 * canTryAbortX: canTryAbortX(&CAND1, 1), the first transmit mailbox, since
 *	the start does not tell the mailbox of its frame. It returns nothing:
 *	the number is 0.
 *
 * Notifications:
 * txempty_cb: the callback txempty_cb of CAND1, "One or more transmission
 *	mailbox become available". It is passed on once for each mailbox that
 *	its flags name by CAN_MAILBOX_TO_MASK(), and once if they name none;
 *	with no request, since the start does not tell the mailbox of its
 *	frame, and with no number of data units.
 * txempty_event: the event source of CAND1, which this build does not have:
 *	halconf.h of the bench sets CAN_ENFORCE_USE_CALLBACKS, "Enforces the
 *	driver to use direct callbacks rather than OSAL events".
 *
 * Every call is made in every place; canTryAbortX() is marked @xclass, "this
 * function can be invoked from any context".
 */
#include "hal.h"

#include "adapter.h"

static const char TXEMPTY_CB[] = "txempty_cb";

/* The frames of the starts of a round, one for each start; after FRAMES
 * starts in a round the first is taken again.
 */
#define FRAMES 64U

static CANTxFrame frames[FRAMES];
static uint32_t starts;

/* No option of the MCR; adapter_speed() sets the BTR. */
static CANConfig config = { .mcr = 0U };

static void txempty(CANDriver *canp, uint32_t flags)
{
	unsigned int mailboxes = 0U;
	canmbx_t mailbox;

	(void)canp;
	for (mailbox = 1U; mailbox <= CAN_TX_MAILBOXES; mailbox++) {
		if (flags & CAN_MAILBOX_TO_MASK(mailbox))
			mailboxes++;
	}
	for (; mailboxes > 1U; mailboxes--)
		core_also(TXEMPTY_CB, NULL, -1);
	core_note(TXEMPTY_CB, NULL, -1);
}

/* In the main program with interrupts enabled. */
static bool in_thread(void)
{
	return __get_IPSR() == 0U && __get_PRIMASK() == 0U &&
	       __get_BASEPRI() == 0U;
}

static int32_t transmit(uint8_t *data, uint32_t size)
{
	CANTxFrame *frame;
	uint32_t i;

	frame = &frames[__atomic_fetch_add(&starts, 1U, __ATOMIC_RELAXED) %
			FRAMES];
	frame->IDE = CAN_IDE_STD;
	frame->RTR = CAN_RTR_DATA;
	frame->DLC = size;
	frame->SID = data[0];
	for (i = 0U; i < size && i < sizeof(frame->data8); i++)
		frame->data8[i] = data[i];
	if (!in_thread())
		return canTryTransmitI(&CAND1, CAN_ANY_MAILBOX, frame);
	return canTransmitTimeout(&CAND1, CAN_ANY_MAILBOX, frame,
				  TIME_IMMEDIATE);
}

static int32_t try_abort(uint8_t *data, uint32_t size)
{
	(void)data;
	(void)size;
	canTryAbortX(&CAND1, 1U);
	return 0;
}

const adapter_call adapter_calls[] = {
	transmit,
	try_abort,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	starts = 0U;
}

int adapter_init(void)
{
	palSetPadMode(GPIOB, 8U, PAL_MODE_ALTERNATE(9U) |
		      PAL_STM32_PUPDR_PULLUP);
	palSetPadMode(GPIOB, 9U, PAL_MODE_ALTERNATE(9U) |
		      PAL_STM32_OSPEED_HIGHEST | PAL_STM32_PUPDR_PULLUP);
	CAND1.txempty_cb = txempty;
	/* The bit rate until the first adapter_speed(). */
	return adapter_speed(500000U);
}

/* The first bit of 19 down to 8 time quanta that gives the bit rate exactly,
 * an eighth of them, rounded down, after the sample point.
 */
int adapter_speed(uint32_t hz)
{
	const uint32_t clock = STM32_PCLK1;
	uint32_t quanta, prescaler, seg2;

	if (hz == 0U)
		return -1;
	for (quanta = 19U; quanta >= 8U; quanta--) {
		if (hz > clock / quanta || clock % (quanta * hz) != 0U)
			continue;
		prescaler = clock / (quanta * hz);
		if (prescaler > 1024U)
			continue;
		seg2 = quanta / 8U;
		canStop(&CAND1);
		config.btr = CAN_BTR_LBKM | CAN_BTR_SJW(0U) |
			     CAN_BTR_TS2(seg2 - 1U) |
			     CAN_BTR_TS1(quanta - seg2 - 2U) |
			     CAN_BTR_BRP(prescaler - 1U);
		return canStart(&CAND1, &config) == MSG_OK ? 0 : -1;
	}
	return -1;
}
