/* CAN of ChibiOS, transmission: 0 canTransmitTimeout with TIME_IMMEDIATE, 1 canTryAbortX
 * for each of the three mailboxes. In a callback and with interrupts masked
 * canTryTransmitI takes the place of canTransmitTimeout. Device CAND1, RX on PB8, TX on
 * PB9.
 *
 * C is a flag in the lower 16 bits of txempty_cb, E is a flag in its upper 16 bits, O is
 * rxfull_cb or error_cb. C and E name the request that the mailbox of the flag holds, O
 * names none. None of them tells an amount.
 *
 * Call 0 returns the return value of canTransmitTimeout. With canTryTransmitI it returns
 * MSG_TIMEOUT if that says that the mailbox is full, else MSG_OK. Call 1 returns 0,
 * because canTryAbortX returns nothing.
 *
 * Not made: call 0 for a mailbox while another call 0 for the same mailbox runs. Until
 * both have returned it is not known which of the two requests the mailbox holds, and a
 * flag tells the mailbox only.
 */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "../../stacks/chibios/chibios.h"

#define CAN_PIN_MODE \
	(PAL_MODE_ALTERNATE(9) | PAL_STM32_OSPEED_HIGHEST | PAL_STM32_PUPDR_PULLUP)

/* With CAN_MCR_TXFP the mailboxes send in the order of the requests. */
static CANConfig config = { .mcr = CAN_MCR_TXFP };

/* Lets in the identifier 0x7FF only, which no frame has. */
static const CANFilter filter = {
	.filter = 0,
	.mode = 1,
	.scale = 1,
	.assignment = 0,
	.register1 = 0x7FFu << 21,
	.register2 = 0x7FFu << 21,
};

/* Per request: its frame, and whether the driver has told its end. */
static CANTxFrame frames[ADAPTER_REQUESTS];
static volatile bool ended[ADAPTER_REQUESTS];

/* Per mailbox, counted from 1: the last request that the driver has accepted for it, and
 * the request of a call 0 that runs for it.
 */
static const void *volatile held[CAN_TX_MAILBOXES + 1];
static const void *volatile offered[CAN_TX_MAILBOXES + 1];

static volatile canmbx_t used; /* the mailbox of the last call 0, 0 before the first */

/* Whether the driver has told the end of the request, or there is no request. */
static bool has_ended(const void *request)
{
	return request == NULL || ended[bench_request(request)];
}

static canmbx_t after(canmbx_t mailbox)
{
	return mailbox % CAN_TX_MAILBOXES + 1u;
}

/* The first mailbox, in turn and beginning after `last`, whose last request has ended; if
 * there is none, the one after `last`.
 */
static canmbx_t choose(canmbx_t last)
{
	canmbx_t mailbox = after(last);
	unsigned i;

	for (i = 0; i < CAN_TX_MAILBOXES; i++) {
		if (has_ended(held[mailbox])) {
			return mailbox;
		}
		mailbox = after(mailbox);
	}
	return after(last);
}

/* Chooses the mailbox for a request and marks it, so that no other call 0 takes it.
 * Returns 0 if a call 0 runs for it already. Before the mark is set, a callback can come
 * in and take the mailbox with a call 0 of its own; so the choice counts only if it is
 * still the same afterwards.
 */
static canmbx_t take_mailbox(const void *data)
{
	for (;;) {
		canmbx_t last = used;
		canmbx_t mailbox = choose(last);

		if (offered[mailbox] != NULL) {
			return 0;
		}
		used = mailbox;
		offered[mailbox] = data;
		if (choose(last) == mailbox) {
			return mailbox;
		}
		offered[mailbox] = NULL;
	}
}

static int32_t transmit(uint8_t *data, uint32_t size)
{
	CANTxFrame *frame = &frames[bench_request(data)];
	canmbx_t mailbox;
	msg_t rc;

	frame->DLC = size;
	frame->RTR = CAN_RTR_DATA;
	frame->IDE = CAN_IDE_STD;
	frame->SID = 0x123u;
	memcpy(frame->data8, data, size);

	mailbox = take_mailbox(data);
	if (mailbox == 0u) {
		return REFUSED;
	}
	if (class_i_only()) {
		syssts_t zone = osalSysGetStatusAndLockX();

		rc = canTryTransmitI(&CAND1, mailbox, frame) ? MSG_TIMEOUT : MSG_OK;
		osalSysRestoreStatusX(zone);
	} else {
		rc = canTransmitTimeout(&CAND1, mailbox, frame, TIME_IMMEDIATE);
	}
	if (rc == MSG_OK) {
		held[mailbox] = data;
	}
	offered[mailbox] = NULL;
	return rc;
}

static int32_t abort_all(uint8_t *data, uint32_t size)
{
	canmbx_t mailbox;

	for (mailbox = 1; mailbox <= CAN_TX_MAILBOXES; mailbox++) {
		canTryAbortX(&CAND1, mailbox);
	}
	return 0;
}

const adapter_call adapter_calls[] = { transmit, abort_all };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

/* Records that the driver has told the end of the request that the mailbox holds, and
 * returns this request. While a call 0 runs for the mailbox, that is the request before it
 * as long as its end has not been told, and the request of the call after that. A flag
 * beyond the three mailboxes means no request.
 */
static const void *end_request(canmbx_t mailbox)
{
	const void *request;

	if (mailbox > CAN_TX_MAILBOXES) {
		return NULL;
	}
	request = held[mailbox];
	if (has_ended(request) && offered[mailbox] != NULL) {
		request = offered[mailbox];
	}
	if (request != NULL) {
		ended[bench_request(request)] = true;
	}
	return request;
}

static void pass_on(char kind, const void *request, bool last)
{
	if (last) {
		bench_note(kind, request, -1);
	} else {
		bench_also(kind, request, -1);
	}
}

/* Each flag is a notification of its own. Both flags of a mailbox mean the same request. */
static void on_txempty(CANDriver *canp, uint32_t flags)
{
	canmbx_t mailbox;

	for (mailbox = 1; flags != 0u; mailbox++) {
		uint32_t lower = flags & CAN_MAILBOX_TO_MASK(mailbox);
		uint32_t upper = flags & (CAN_MAILBOX_TO_MASK(mailbox) << 16);
		const void *request;

		if ((lower | upper) == 0u) {
			continue;
		}
		request = end_request(mailbox);
		if (lower != 0u) {
			flags &= ~lower;
			pass_on('C', request, flags == 0u);
		}
		if (upper != 0u) {
			flags &= ~upper;
			pass_on('E', request, flags == 0u);
		}
	}
}

/* rxfull_cb and error_cb */
static void on_other(CANDriver *canp, uint32_t flags)
{
	bench_note('O', NULL, -1);
}

void adapter_round(void)
{
	canmbx_t mailbox;
	unsigned request;

	for (request = 0; request < ADAPTER_REQUESTS; request++) {
		ended[request] = false;
	}
	for (mailbox = 1; mailbox <= CAN_TX_MAILBOXES; mailbox++) {
		held[mailbox] = NULL;
		offered[mailbox] = NULL;
	}
	used = 0;
}

/* Leaves the driver stopped: adapter_speed() starts it. */
int adapter_init(void)
{
	if (CAND1.state == CAN_UNINIT) {
		halInit(); /* the documented way to initialise the driver */
	}
	palSetPadMode(GPIOB, 8u, CAN_PIN_MODE);
	palSetPadMode(GPIOB, 9u, CAN_PIN_MODE);
	canSTM32SetFilters(&CAND1, STM32_CAN_MAX_FILTERS, 1, &filter);
	CAND1.txempty_cb = on_txempty;
	CAND1.rxfull_cb = on_other;
	CAND1.error_cb = on_other;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	canStop(&CAND1);
	config.btr = CAN_BTR_LBKM | CAN_BTR_SJW(0) | CAN_BTR_TS2(1) | CAN_BTR_TS1(12) |
		     CAN_BTR_BRP(STM32_PCLK1 / 16u / hz - 1u);
	return canStart(&CAND1, &config) == HAL_RET_SUCCESS ? 0 : -1;
}
