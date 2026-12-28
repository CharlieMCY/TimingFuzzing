/* Adapter of the SMARTCARD driver of ST's HAL, sending by DMA, on USART3 in
 * smartcard mode with its data line on PB10.
 *
 * Calls, in the order of the contract:
 * - HAL_SMARTCARD_Transmit_DMA is HAL_SMARTCARD_Transmit_DMA() with the buffer
 *   and the size. The HAL status that it returns is the number: HAL_OK 0,
 *   HAL_ERROR 1, HAL_BUSY 2, HAL_TIMEOUT 3.
 * - HAL_SMARTCARD_AbortTransmit_IT is HAL_SMARTCARD_AbortTransmit_IT(). The
 *   HAL status that it returns is the number.
 * - HAL_SMARTCARD_GetState is HAL_SMARTCARD_GetState(). The state code that
 *   it returns is the number, as it is.
 *
 * Notifications, each passed on with neither buffer (0) nor number of data
 * units (-1), as the callbacks get nothing but the handle:
 * - HAL_SMARTCARD_TxCpltCallback stands for a call of
 *   HAL_SMARTCARD_TxCpltCallback().
 * - HAL_SMARTCARD_ErrorCallback stands for a call of
 *   HAL_SMARTCARD_ErrorCallback().
 * - HAL_SMARTCARD_AbortTransmitCpltCallback stands for a call of
 *   HAL_SMARTCARD_AbortTransmitCpltCallback().
 *
 * Calls not made: none. The documentation forbids none of the three calls at
 * any moment or in any place, and says of none of them that it can block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_SMARTCARD_TxCpltCallback";
static const char note_error[] = "HAL_SMARTCARD_ErrorCallback";
static const char note_abort_tx[] = "HAL_SMARTCARD_AbortTransmitCpltCallback";

static DMA_HandleTypeDef dma_tx = {
	.Instance = DMA1_Channel2,
	.Init = {
		.Request = DMA_REQUEST_2, /* USART3_TX */
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

static SMARTCARD_HandleTypeDef card = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 9600, /* until the first adapter_speed() */
		.WordLength = SMARTCARD_WORDLENGTH_9B,
		.StopBits = SMARTCARD_STOPBITS_1_5,
		.Parity = SMARTCARD_PARITY_EVEN,
		.Mode = SMARTCARD_MODE_TX,
		.CLKPolarity = SMARTCARD_POLARITY_LOW,
		.CLKPhase = SMARTCARD_PHASE_1EDGE,
		.CLKLastBit = SMARTCARD_LASTBIT_DISABLE,
		.OneBitSampling = SMARTCARD_ONE_BIT_SAMPLE_DISABLE,
		.Prescaler = 10, /* smartcard clock, on no pin */
		.GuardTime = 0,
		.NACKEnable = SMARTCARD_NACK_DISABLE,
		.TimeOutEnable = SMARTCARD_TIMEOUT_DISABLE,
		.AutoRetryCount = 0,
	},
	.AdvancedInit = {
		.AdvFeatureInit = SMARTCARD_ADVFEATURE_NO_INIT,
		.TxCompletionIndication = SMARTCARD_TC,
	},
};

void HAL_SMARTCARD_TxCpltCallback(SMARTCARD_HandleTypeDef *hsc)
{
	core_note(note_tx_cplt, NULL, -1);
}

void HAL_SMARTCARD_ErrorCallback(SMARTCARD_HandleTypeDef *hsc)
{
	core_note(note_error, NULL, -1);
}

void HAL_SMARTCARD_AbortTransmitCpltCallback(SMARTCARD_HandleTypeDef *hsc)
{
	core_note(note_abort_tx, NULL, -1);
}

void HAL_SMARTCARD_MspInit(SMARTCARD_HandleTypeDef *hsc)
{
	GPIO_InitTypeDef pin = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_OD,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &pin);
	if (HAL_DMA_Init(&dma_tx) == HAL_OK)
		__HAL_LINKDMA(hsc, hdmatx, dma_tx);
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void USART3_IRQHandler(void)
{
	HAL_SMARTCARD_IRQHandler(&card);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_Transmit_DMA(&card, data, (uint16_t)size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_AbortTransmit_IT(&card);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return (int32_t)HAL_SMARTCARD_GetState(&card);
}

const adapter_call adapter_calls[] = {
	transmit_dma,
	abort_transmit_it,
	get_state,
};
const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	if (HAL_SMARTCARD_Init(&card) != HAL_OK || !card.hdmatx)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	card.Init.BaudRate = hz;
	return HAL_SMARTCARD_Init(&card) == HAL_OK ? 0 : -1;
}
