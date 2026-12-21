/* CAN: 0 HAL_CAN_AddTxMessage, 1 HAL_CAN_AbortTxRequest for all three mailboxes
 * together, 2 HAL_CAN_IsTxMessagePending for all three mailboxes together. Device CAN1,
 * in loopback mode. C is any of the three HAL_CAN_TxMailbox<n>CompleteCallback, A any of
 * the three HAL_CAN_TxMailbox<n>AbortCallback, E is HAL_CAN_ErrorCallback. C and A name
 * the request that their mailbox holds, E names none, and none of them tells an amount.
 * Each call returns the return value of the driver.
 *
 * Not made: none. The documentation forbids none of these calls, neither in a callback
 * nor with interrupts masked. It asks to wait for a free mailbox before
 * HAL_CAN_AddTxMessage in polling mode only; the adapter uses the interrupt mode.
 */
#include <string.h>

#include "../hal.h"

#define ALL_MAILBOXES (CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2)

static CAN_HandleTypeDef can = {
	.Instance = CAN1,
	.Init = {
		.Mode = CAN_BTR_LBKM, /* loopback */
		.SyncJumpWidth = CAN_SJW_1TQ,
		.TimeSeg1 = CAN_BS1_13TQ,
		.TimeSeg2 = CAN_BS2_2TQ,
		.TimeTriggeredMode = DISABLE,
		.AutoBusOff = DISABLE,
		.AutoWakeUp = DISABLE,
		.AutoRetransmission = ENABLE,
		.ReceiveFifoLocked = DISABLE,
		.TransmitFifoPriority = ENABLE, /* send in the order of the requests */
	},
};

/* What belongs to a request, under bench_request(). */
static struct request {
	CAN_TxHeaderTypeDef header;
	const void *data;
	uint32_t mailbox; /* the driver writes it; 0 if no mailbox has the request */
	unsigned order; /* among the starts of the round, from 1 */
} requests[ADAPTER_REQUESTS];

static unsigned starts; /* in this round */

/* The buffer of the request that a mailbox holds. The driver puts several requests of a
 * round into the same mailbox, one after another: it holds the one started last.
 */
static const void *held_by(uint32_t mailbox)
{
	const void *data = NULL;
	unsigned order = 0;

	for (unsigned i = 0; i < ADAPTER_REQUESTS; i++) {
		if (requests[i].mailbox == mailbox && requests[i].order > order) {
			order = requests[i].order;
			data = requests[i].data;
		}
	}
	return data;
}

/* Defines the callback of a mailbox: it means the request that the mailbox holds. */
#define MAILBOX_NOTE(kind, callback, mailbox)                                                      \
	void callback(CAN_HandleTypeDef *h)                                                        \
	{                                                                                          \
		bench_note(kind, held_by(mailbox), -1);                                            \
	}

MAILBOX_NOTE('C', HAL_CAN_TxMailbox0CompleteCallback, CAN_TX_MAILBOX0)
MAILBOX_NOTE('C', HAL_CAN_TxMailbox1CompleteCallback, CAN_TX_MAILBOX1)
MAILBOX_NOTE('C', HAL_CAN_TxMailbox2CompleteCallback, CAN_TX_MAILBOX2)
MAILBOX_NOTE('A', HAL_CAN_TxMailbox0AbortCallback, CAN_TX_MAILBOX0)
MAILBOX_NOTE('A', HAL_CAN_TxMailbox1AbortCallback, CAN_TX_MAILBOX1)
MAILBOX_NOTE('A', HAL_CAN_TxMailbox2AbortCallback, CAN_TX_MAILBOX2)
HAL_NOTE('E', HAL_CAN_ErrorCallback, CAN_HandleTypeDef)

static int32_t add_message(uint8_t *data, uint32_t size)
{
	struct request *request = &requests[bench_request(data)];
	HAL_StatusTypeDef status;

	request->header = (CAN_TxHeaderTypeDef){
		.StdId = 0x123, /* the same for all: it does not decide the order */
		.IDE = CAN_ID_STD,
		.RTR = CAN_RTR_DATA,
		.DLC = size,
		.TransmitGlobalTime = DISABLE,
	};
	request->data = data;
	request->mailbox = 0;
	/* Atomic, because a call can interrupt another one. */
	request->order = __atomic_add_fetch(&starts, 1u, __ATOMIC_RELAXED);

	status = HAL_CAN_AddTxMessage(&can, &request->header, data, &request->mailbox);
	if (status != HAL_OK) {
		request->mailbox = 0; /* the driver tells it for accepted requests only */
	}
	return status;
}

static int32_t abort_requests(uint8_t *data, uint32_t size)
{
	return HAL_CAN_AbortTxRequest(&can, ALL_MAILBOXES);
}

static int32_t is_pending(uint8_t *data, uint32_t size)
{
	return HAL_CAN_IsTxMessagePending(&can, ALL_MAILBOXES);
}

const adapter_call adapter_calls[] = { add_message, abort_requests, is_pending };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	memset(requests, 0, sizeof(requests));
	starts = 0;
}

/* The driver itself starts in adapter_speed(), because HAL_CAN_Init() needs the rate. */
int adapter_init(void)
{
	__HAL_RCC_CAN1_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF9_CAN1);
	HAL_IRQ(CAN1_TX_IRQn, HAL_CAN_IRQHandler, &can);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	can.Init.Prescaler = HAL_RCC_GetPCLK1Freq() / 16u / hz; /* 1 + 13 + 2 quanta in a bit */
	if (can.Init.Prescaler == 0u || can.Init.Prescaler > 1024u) {
		return -1; /* the device cannot make this rate */
	}
	if (HAL_CAN_GetState(&can) == HAL_CAN_STATE_LISTENING && HAL_CAN_Stop(&can) != HAL_OK) {
		return -1;
	}
	if (HAL_CAN_Init(&can) != HAL_OK || HAL_CAN_Start(&can) != HAL_OK ||
	    HAL_CAN_ActivateNotification(&can, CAN_IT_TX_MAILBOX_EMPTY) != HAL_OK) {
		return -1;
	}
	return 0;
}
