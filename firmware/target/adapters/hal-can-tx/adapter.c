/* Adapter of the CAN driver of ST's HAL (stm32l4xx_hal_can.c) for transmission: CAN1 in
 * loopback mode, transmitting on PB9 and receiving on PB8.
 *
 * Calls:
 * - HAL_CAN_AddTxMessage: HAL_CAN_AddTxMessage() with a data frame whose standard 11-bit
 *   identifier is the value of the data, whose `size` data bytes are the buffer, and which
 *   asks for no time stamp. The number is the HAL status that it returns.
 * - HAL_CAN_AbortTxRequest: HAL_CAN_AbortTxRequest() for Tx mailboxes 0, 1 and 2. The
 *   number is the HAL status that it returns.
 * - HAL_CAN_IsTxMessagePending: HAL_CAN_IsTxMessagePending() for Tx mailboxes 0, 1 and 2.
 *   The number is its result, 1 or 0.
 *
 * Notifications: each name stands for the callback of that name. It is passed on with the
 * buffer of the last request for which HAL_CAN_AddTxMessage() returned the mailbox of the
 * callback in pTxMailbox, and -1.
 *
 * Calls not made: none. The documentation forbids no call in any place and says of none
 * that it can block. Of the callbacks it says: "the process can be controlled through the
 * available user callbacks: HAL_CAN_xxxCallback(), using same APIs HAL_CAN_GetRxMessage()
 * and HAL_CAN_AddTxMessage()."
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char tx_mailbox0_complete[] = "HAL_CAN_TxMailbox0CompleteCallback";
static const char tx_mailbox1_complete[] = "HAL_CAN_TxMailbox1CompleteCallback";
static const char tx_mailbox2_complete[] = "HAL_CAN_TxMailbox2CompleteCallback";
static const char tx_mailbox0_abort[] = "HAL_CAN_TxMailbox0AbortCallback";
static const char tx_mailbox1_abort[] = "HAL_CAN_TxMailbox1AbortCallback";
static const char tx_mailbox2_abort[] = "HAL_CAN_TxMailbox2AbortCallback";

#define MAILBOXES 3
#define ALL_MAILBOXES (CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2)
#define LEVELS 2 /* starts in the main program, starts in callbacks */

/* What a start hands to the driver, and the mailbox that the driver returns for it. */
struct request {
	CAN_TxHeaderTypeDef header;
	const uint8_t *data;
	uint32_t mailbox;
};

static CAN_HandleTypeDef hcan;

/* Each record is in one place: in in_mailbox[], as the last request for which the driver
 * returned that mailbox, or in spare[], for the next start at that level. A start that the
 * driver accepts swaps the two. in_call[] holds the start of each level while its call runs.
 */
static struct request requests[MAILBOXES + LEVELS];
static struct request *in_mailbox[MAILBOXES] = { &requests[0], &requests[1], &requests[2] };
static struct request *spare[LEVELS] = { &requests[3], &requests[4] };
static struct request *volatile in_call[LEVELS];
static volatile unsigned int level;

static const uint8_t *request_in(int m)
{
	unsigned int l;

	for (l = 0; l < LEVELS; l++) {
		struct request *r = in_call[l];

		if (r && r->mailbox == CAN_TX_MAILBOX0 << m)
			return r->data;
	}
	return in_mailbox[m]->data;
}

void CAN1_TX_IRQHandler(void)
{
	HAL_CAN_IRQHandler(&hcan);
}

void HAL_CAN_MspInit(CAN_HandleTypeDef *h)
{
	GPIO_InitTypeDef tx = { .Pin = GPIO_PIN_9, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
				.Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF9_CAN1 };
	GPIO_InitTypeDef rx = { .Pin = GPIO_PIN_8, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_PULLUP,
				.Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF9_CAN1 };

	__HAL_RCC_CAN1_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &rx);
	HAL_GPIO_Init(GPIOB, &tx);
	HAL_NVIC_SetPriority(CAN1_TX_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(CAN1_TX_IRQn);
}

void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox0_complete, request_in(0), -1);
}

void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox1_complete, request_in(1), -1);
}

void HAL_CAN_TxMailbox2CompleteCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox2_complete, request_in(2), -1);
}

void HAL_CAN_TxMailbox0AbortCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox0_abort, request_in(0), -1);
}

void HAL_CAN_TxMailbox1AbortCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox1_abort, request_in(1), -1);
}

void HAL_CAN_TxMailbox2AbortCallback(CAN_HandleTypeDef *h)
{
	core_note(tx_mailbox2_abort, request_in(2), -1);
}

static int mailbox_number(uint32_t mailbox)
{
	int m;

	for (m = 0; m < MAILBOXES; m++)
		if (mailbox == CAN_TX_MAILBOX0 << m)
			return m;
	return -1;
}

static int32_t add_tx_message(uint8_t *data, uint32_t size)
{
	unsigned int l = level++;
	struct request *r = spare[l];
	HAL_StatusTypeDef status;
	int m;

	r->header = (CAN_TxHeaderTypeDef){ .StdId = data[0], .IDE = CAN_ID_STD,
					   .RTR = CAN_RTR_DATA, .DLC = size,
					   .TransmitGlobalTime = DISABLE };
	r->data = data;
	r->mailbox = 0;
	in_call[l] = r;
	status = HAL_CAN_AddTxMessage(&hcan, &r->header, data, &r->mailbox);
	m = mailbox_number(r->mailbox);
	if (status == HAL_OK && m >= 0)
		spare[l] = __atomic_exchange_n(&in_mailbox[m], r, __ATOMIC_SEQ_CST);
	in_call[l] = NULL;
	level--;
	return status;
}

static int32_t abort_tx_request(uint8_t *data, uint32_t size)
{
	return HAL_CAN_AbortTxRequest(&hcan, ALL_MAILBOXES);
}

static int32_t is_tx_message_pending(uint8_t *data, uint32_t size)
{
	return HAL_CAN_IsTxMessagePending(&hcan, ALL_MAILBOXES);
}

const adapter_call adapter_calls[] = {
	add_tx_message,
	abort_tx_request,
	is_tx_message_pending,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	unsigned int i;

	for (i = 0; i < MAILBOXES + LEVELS; i++)
		requests[i].data = NULL;
}

int adapter_init(void)
{
	hcan.Instance = CAN1;
	hcan.Init = (CAN_InitTypeDef){
		.Prescaler = 8, /* 500 kbit/s until adapter_speed() */
		.Mode = CAN_MODE_LOOPBACK,
		.SyncJumpWidth = CAN_SJW_1TQ,
		.TimeSeg1 = CAN_BS1_16TQ,
		.TimeSeg2 = CAN_BS2_3TQ,
		.TimeTriggeredMode = DISABLE,
		.AutoBusOff = DISABLE,
		.AutoWakeUp = DISABLE,
		.AutoRetransmission = DISABLE,
		.ReceiveFifoLocked = DISABLE,
		.TransmitFifoPriority = DISABLE,
	};
	if (HAL_CAN_Init(&hcan) != HAL_OK ||
	    HAL_CAN_ActivateNotification(&hcan, CAN_IT_TX_MAILBOX_EMPTY) != HAL_OK ||
	    HAL_CAN_Start(&hcan) != HAL_OK)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	uint32_t clock = HAL_RCC_GetPCLK1Freq();
	uint32_t quanta, seg2;

	/* the most time quanta, of 20 to 8, that give hz exactly; sampling near 7/8 of a bit */
	for (quanta = 20; quanta >= 8; quanta--)
		if (hz && clock % quanta == 0 && clock / quanta % hz == 0 &&
		    clock / quanta / hz <= 1024)
			break;
	if (quanta < 8)
		return -1;
	seg2 = (quanta + 4) / 8;
	hcan.Init.Prescaler = clock / quanta / hz;
	hcan.Init.TimeSeg1 = (quanta - seg2 - 2) << CAN_BTR_TS1_Pos;
	hcan.Init.TimeSeg2 = (seg2 - 1) << CAN_BTR_TS2_Pos;
	if (HAL_CAN_Stop(&hcan) != HAL_OK || HAL_CAN_Init(&hcan) != HAL_OK ||
	    HAL_CAN_Start(&hcan) != HAL_OK)
		return -1;
	return 0;
}
