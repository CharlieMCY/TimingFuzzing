/* Adapter of ST's HAL CAN driver for transmission: CAN1 in loopback mode, transmit
 * line PB9, receive line PB8, data frames with an identifier of 11 bits.
 *
 * Calls, in the order of the contract:
 * - HAL_CAN_AddTxMessage: HAL_CAN_AddTxMessage(&can, &header, data, &mailbox), the
 *   header with StdId = data[0], the value of the data, IDE = CAN_ID_STD,
 *   RTR = CAN_RTR_DATA, DLC = size and TransmitGlobalTime = DISABLE. The number is
 *   the HAL status that it returns.
 * - HAL_CAN_AbortTxRequest: HAL_CAN_AbortTxRequest(&can, Tx mailboxes 0, 1 and 2).
 *   The number is the HAL status that it returns.
 * - HAL_CAN_IsTxMessagePending: HAL_CAN_IsTxMessagePending(&can, Tx mailboxes 0, 1
 *   and 2). The number is the status that it returns, 1 or 0.
 *
 * Notifications, N = 0, 1, 2: the name HAL_CAN_TxMailboxNCompleteCallback stands for
 * the callback HAL_CAN_TxMailboxNCompleteCallback(), the name
 * HAL_CAN_TxMailboxNAbortCallback for the callback HAL_CAN_TxMailboxNAbortCallback().
 * Each passes the buffer of the newest accepted start of the round for which
 * HAL_CAN_AddTxMessage() has returned Tx mailbox N, or 0 if there is none, and -1:
 * the callbacks report no number of data units. For this the adapter keeps, for
 * each start, its buffer and the variable into which HAL_CAN_AddTxMessage() returns
 * the mailbox; both are written before the driver is called.
 *
 * Every call is made in every place: the documentation forbids none of the three
 * calls at any moment or in any place, and it names HAL_CAN_AddTxMessage() for the
 * callbacks: "Then, the process can be controlled through the available user
 * callbacks: HAL_CAN_xxxCallback(), using same APIs HAL_CAN_GetRxMessage() and
 * HAL_CAN_AddTxMessage()."
 */
#include <string.h>

#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char complete0[] = "HAL_CAN_TxMailbox0CompleteCallback";
static const char complete1[] = "HAL_CAN_TxMailbox1CompleteCallback";
static const char complete2[] = "HAL_CAN_TxMailbox2CompleteCallback";
static const char abort0[] = "HAL_CAN_TxMailbox0AbortCallback";
static const char abort1[] = "HAL_CAN_TxMailbox1AbortCallback";
static const char abort2[] = "HAL_CAN_TxMailbox2AbortCallback";

#define MAILBOXES (CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2)
#define STARTS 64u /* the newest starts of a round that the adapter keeps */

static struct start {
	const uint8_t *data;
	uint32_t mailbox; /* as HAL_CAN_AddTxMessage() returns it, 0 for a refused start */
} starts[STARTS];
static uint32_t start_count; /* starts of the round */

static CAN_HandleTypeDef can = {
	.Instance = CAN1,
	.Init = { .Prescaler = 10, .Mode = CAN_MODE_LOOPBACK, .SyncJumpWidth = CAN_SJW_1TQ,
		  .TimeSeg1 = CAN_BS1_13TQ, .TimeSeg2 = CAN_BS2_2TQ, /* 500 kbit/s */
		  .TimeTriggeredMode = DISABLE, .AutoBusOff = DISABLE, .AutoWakeUp = DISABLE,
		  .AutoRetransmission = ENABLE, .ReceiveFifoLocked = DISABLE,
		  .TransmitFifoPriority = DISABLE },
};

static const uint8_t *request_in(uint32_t mailbox)
{
	uint32_t count = start_count, i;

	for (i = 1; i <= count && i <= STARTS; i++) {
		if (starts[(count - i) % STARTS].mailbox == mailbox)
			return starts[(count - i) % STARTS].data;
	}
	return 0;
}

void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *hcan)
{
	core_note(complete0, request_in(CAN_TX_MAILBOX0), -1);
}

void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *hcan)
{
	core_note(complete1, request_in(CAN_TX_MAILBOX1), -1);
}

void HAL_CAN_TxMailbox2CompleteCallback(CAN_HandleTypeDef *hcan)
{
	core_note(complete2, request_in(CAN_TX_MAILBOX2), -1);
}

void HAL_CAN_TxMailbox0AbortCallback(CAN_HandleTypeDef *hcan)
{
	core_note(abort0, request_in(CAN_TX_MAILBOX0), -1);
}

void HAL_CAN_TxMailbox1AbortCallback(CAN_HandleTypeDef *hcan)
{
	core_note(abort1, request_in(CAN_TX_MAILBOX1), -1);
}

void HAL_CAN_TxMailbox2AbortCallback(CAN_HandleTypeDef *hcan)
{
	core_note(abort2, request_in(CAN_TX_MAILBOX2), -1);
}

void CAN1_TX_IRQHandler(void)
{
	HAL_CAN_IRQHandler(&can);
}

void HAL_CAN_MspInit(CAN_HandleTypeDef *hcan)
{
	GPIO_InitTypeDef tx = { .Pin = GPIO_PIN_9, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
				.Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF9_CAN1 };
	GPIO_InitTypeDef rx = { .Pin = GPIO_PIN_8, .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_PULLUP,
				.Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF9_CAN1 };

	__HAL_RCC_CAN1_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	HAL_GPIO_Init(GPIOB, &rx);
	HAL_NVIC_SetPriority(CAN1_TX_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(CAN1_TX_IRQn);
}

static int32_t add_tx_message(uint8_t *data, uint32_t size)
{
	struct start *start = &starts[__atomic_fetch_add(&start_count, 1u, __ATOMIC_RELAXED) % STARTS];
	const CAN_TxHeaderTypeDef header = { .StdId = data[0], .IDE = CAN_ID_STD,
					     .RTR = CAN_RTR_DATA, .DLC = size,
					     .TransmitGlobalTime = DISABLE };
	HAL_StatusTypeDef status;

	start->mailbox = 0;
	start->data = data;
	status = HAL_CAN_AddTxMessage(&can, &header, data, &start->mailbox);
	if (status != HAL_OK)
		start->mailbox = 0;
	return status;
}

static int32_t abort_tx_request(uint8_t *data, uint32_t size)
{
	return HAL_CAN_AbortTxRequest(&can, MAILBOXES);
}

static int32_t is_tx_message_pending(uint8_t *data, uint32_t size)
{
	return HAL_CAN_IsTxMessagePending(&can, MAILBOXES);
}

const adapter_call adapter_calls[] = { add_tx_message, abort_tx_request, is_tx_message_pending };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
	memset(starts, 0, sizeof(starts));
	start_count = 0;
}

int adapter_init(void)
{
	if (HAL_CAN_Init(&can) != HAL_OK ||
	    HAL_CAN_ActivateNotification(&can, CAN_IT_TX_MAILBOX_EMPTY) != HAL_OK ||
	    HAL_CAN_Start(&can) != HAL_OK)
		return -1;
	return 0;
}

/* 16 time quanta to a bit, or the most below that down to 8 that give the bit
 * rate exactly; the sample point at 7/8 of the bit.
 */
int adapter_speed(uint32_t hz)
{
	uint32_t clock = HAL_RCC_GetPCLK1Freq(), quanta, prescaler = 0, sample;

	for (quanta = 16; hz && quanta >= 8; quanta--) {
		prescaler = clock / quanta / hz;
		if (prescaler * quanta * hz == clock && prescaler <= 1024)
			break;
	}
	if (!hz || quanta < 8)
		return -1;
	sample = quanta * 7 / 8;
	can.Init.Prescaler = prescaler;
	can.Init.TimeSeg1 = (sample - 2) << CAN_BTR_TS1_Pos;
	can.Init.TimeSeg2 = (quanta - sample - 1) << CAN_BTR_TS2_Pos;
	if (HAL_CAN_Stop(&can) != HAL_OK || HAL_CAN_Init(&can) != HAL_OK ||
	    HAL_CAN_Start(&can) != HAL_OK)
		return -1;
	return 0;
}
