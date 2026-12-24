/* HAL_CAN_AbortTxRequest() while the completion of another mailbox waits to be served.
 *
 * Each run sends two frames in loopback mode. The Tx complete callback of the first
 * frame waits for a delay and then aborts all mailboxes. Right is: the second frame
 * gets a Tx complete callback if it was sent, and a Tx abort callback if it was not.
 */
#include "hal.h"

#define ALL (CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2)

static CAN_HandleTypeDef can;
static uint32_t delay;
static int first; /* the callback of the first frame has not come yet */

void CAN1_TX_IRQHandler(void)
{
	HAL_CAN_IRQHandler(&can);
}

void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *h)
{
	note("frame 1: Tx complete callback");
	if (first) {
		first = 0;
		wait_cycles(cycles(), delay);
		HAL_CAN_AbortTxRequest(&can, ALL);
	}
}

void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *h)
{
	note("frame 2: Tx complete callback");
}

void HAL_CAN_TxMailbox1AbortCallback(CAN_HandleTypeDef *h)
{
	note("frame 2: Tx abort callback");
}

static void init(void) /* CAN1 in loopback mode at 1 Mbit/s, RX on PB8, TX on PB9 */
{
	CAN_FilterTypeDef all = { .FilterMode = CAN_FILTERMODE_IDMASK, .FilterScale = CAN_FILTERSCALE_32BIT,
				  .FilterFIFOAssignment = CAN_RX_FIFO0, .FilterActivation = ENABLE };

	__HAL_RCC_CAN1_CLK_ENABLE();
	__HAL_RCC_CAN1_FORCE_RESET();
	__HAL_RCC_CAN1_RELEASE_RESET();
	pin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_AF_PP, GPIO_AF9_CAN1);
	memset(&can, 0, sizeof(can));
	can.Instance = CAN1;
	can.Init = (CAN_InitTypeDef){ .Prescaler = 5, .Mode = CAN_MODE_LOOPBACK,
				      .SyncJumpWidth = CAN_SJW_1TQ, .TimeSeg1 = CAN_BS1_13TQ,
				      .TimeSeg2 = CAN_BS2_2TQ, .AutoRetransmission = ENABLE,
				      .TransmitFifoPriority = ENABLE };
	HAL_CAN_Init(&can);
	HAL_CAN_ConfigFilter(&can, &all);
	HAL_CAN_Start(&can);
	HAL_CAN_ActivateNotification(&can, CAN_IT_TX_MAILBOX_EMPTY);
	irq(CAN1_TX_IRQn);
}

int main(void)
{
	static const char *const received[] = { "no frame was sent", "1 frame was sent", "2 frames were sent" };
	CAN_TxHeaderTypeDef header = { .StdId = 0x123, .IDE = CAN_ID_STD, .RTR = CAN_RTR_DATA };
	uint8_t data[3] = { 1, 2, 3 };
	uint32_t mailbox;

	board_init();
	put("Two frames; the Tx complete callback of frame 1 calls HAL_CAN_AbortTxRequest() for "
	    "all mailboxes after a delay in CPU cycles (80 MHz)\n");
	for (delay = 0; delay <= 7000; delay += 20) {
		init();
		run_begin();
		first = 1;
		header.DLC = 3;
		HAL_CAN_AddTxMessage(&can, &header, data, &mailbox);
		header.DLC = 2;
		HAL_CAN_AddTxMessage(&can, &header, data, &mailbox);
		HAL_Delay(2);
		note(received[HAL_CAN_GetRxFifoFillLevel(&can, CAN_RX_FIFO0)]);
		run_end(delay);
	}
	sweep_done();
	while (1) {
	}
}
