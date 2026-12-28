/* Adapter of the IrDA driver of ST's HAL, transmitting by DMA: USART3 in IrDA
 * mode with its transmit line on PB10, DMA1 channel 2 with request 2.
 *
 * Calls:
 * - HAL_IRDA_Transmit_DMA: HAL_IRDA_Transmit_DMA() with the buffer of the
 *   bench, one byte for each data unit. The number is its HAL status.
 * - HAL_IRDA_AbortTransmit_IT: HAL_IRDA_AbortTransmit_IT(). The number is its
 *   HAL status.
 * - HAL_IRDA_GetState: HAL_IRDA_GetState(). The number is the state that it
 *   returns.
 *
 * Notifications: each name stands for the callback of that name,
 * HAL_IRDA_TxCpltCallback(), HAL_IRDA_ErrorCallback() and
 * HAL_IRDA_AbortTransmitCpltCallback(). A callback gets nothing but the handle,
 * so each is passed on without a buffer and without a number of data units.
 *
 * No call is left out in any place: the documentation forbids none of them in
 * a callback or with interrupts masked, and says of none of them that it can
 * block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char name_tx_cplt[] = "HAL_IRDA_TxCpltCallback";
static const char name_error[] = "HAL_IRDA_ErrorCallback";
static const char name_abort_tx[] = "HAL_IRDA_AbortTransmitCpltCallback";

static IRDA_HandleTypeDef irda = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 115200,
		.WordLength = IRDA_WORDLENGTH_8B,
		.Parity = IRDA_PARITY_NONE,
		.Mode = IRDA_MODE_TX,
		.Prescaler = 1,
		.PowerMode = IRDA_POWERMODE_NORMAL,
	},
};

static DMA_HandleTypeDef dma_tx = {
	.Instance = DMA1_Channel2,
	.Init = {
		.Request = DMA_REQUEST_2,
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

void HAL_IRDA_TxCpltCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(name_tx_cplt, NULL, -1);
}

void HAL_IRDA_ErrorCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(name_error, NULL, -1);
}

void HAL_IRDA_AbortTransmitCpltCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(name_abort_tx, NULL, -1);
}

void HAL_IRDA_MspInit(IRDA_HandleTypeDef *hirda)
{
	GPIO_InitTypeDef tx = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLDOWN,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);

	HAL_DMA_Init(&dma_tx);
	__HAL_LINKDMA(hirda, hdmatx, dma_tx);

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
	HAL_IRDA_IRQHandler(&irda);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_Transmit_DMA(&irda, data, size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_AbortTransmit_IT(&irda);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_GetState(&irda);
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
	return HAL_IRDA_Init(&irda) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	if (!IS_IRDA_BAUDRATE(hz))
		return -1;
	irda.Init.BaudRate = hz;
	return HAL_IRDA_Init(&irda) == HAL_OK ? 0 : -1;
}
