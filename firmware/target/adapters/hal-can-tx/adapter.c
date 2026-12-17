/* STM32Cube HAL CAN, transmit: 0 HAL_CAN_AddTxMessage, 1 HAL_CAN_AbortTxRequest for
 * all mailboxes. CAN1 in silent loopback mode: only RX, PA11, is set, as the
 * peripheral starts with a recessive bus. The mailboxes send in the order of the
 * requests. The callbacks name a mailbox, but no request.
 */
#include "../hal.h"

static CAN_HandleTypeDef can;

static int32_t tx(uint8_t *data, uint32_t size)
{
	const CAN_TxHeaderTypeDef header = { .StdId = 0x123, .IDE = CAN_ID_STD, .RTR = CAN_RTR_DATA, .DLC = size };
	uint32_t mailbox;

	return HAL_CAN_AddTxMessage(&can, &header, data, &mailbox);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return HAL_CAN_AbortTxRequest(&can, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_CAN_TxMailbox0CompleteCallback, CAN_HandleTypeDef)
HAL_NOTE('C', HAL_CAN_TxMailbox1CompleteCallback, CAN_HandleTypeDef)
HAL_NOTE('C', HAL_CAN_TxMailbox2CompleteCallback, CAN_HandleTypeDef)
HAL_NOTE('A', HAL_CAN_TxMailbox0AbortCallback, CAN_HandleTypeDef)
HAL_NOTE('A', HAL_CAN_TxMailbox1AbortCallback, CAN_HandleTypeDef)
HAL_NOTE('A', HAL_CAN_TxMailbox2AbortCallback, CAN_HandleTypeDef)
HAL_NOTE('E', HAL_CAN_ErrorCallback, CAN_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_CAN1_CLK_ENABLE();
	hal_pins(GPIOA, GPIO_PIN_11, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF9_CAN1);
	HAL_IRQ(CAN1_TX_IRQn, HAL_CAN_IRQHandler, &can);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	if (HAL_CAN_GetState(&can) == HAL_CAN_STATE_LISTENING) {
		HAL_CAN_Stop(&can);
	}
	can.Instance = CAN1;
	can.Init = (CAN_InitTypeDef){ .Prescaler = HAL_RCC_GetPCLK1Freq() / 16u / hz, /* 1 + 13 + 2 quanta */
				      .Mode = CAN_MODE_SILENT_LOOPBACK, .SyncJumpWidth = CAN_SJW_1TQ,
				      .TimeSeg1 = CAN_BS1_13TQ, .TimeSeg2 = CAN_BS2_2TQ,
				      .AutoRetransmission = ENABLE, .TransmitFifoPriority = ENABLE };
	return HAL_CAN_Init(&can) == HAL_OK && HAL_CAN_Start(&can) == HAL_OK &&
	       HAL_CAN_ActivateNotification(&can, CAN_IT_TX_MAILBOX_EMPTY) == HAL_OK ? 0 : -1;
}
