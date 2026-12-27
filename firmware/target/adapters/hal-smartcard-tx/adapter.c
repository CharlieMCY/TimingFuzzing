/* Adapter of the SMARTCARD driver of ST's HAL, sending by DMA: USART3 in
 * smartcard mode with its data line on PB10, DMA1 channel 2.
 *
 * Calls, in the order of the contract:
 *   HAL_SMARTCARD_Transmit_DMA      HAL_SMARTCARD_Transmit_DMA() with the buffer
 *                                   and the size; the number is the
 *                                   HAL_StatusTypeDef that it returns.
 *   HAL_SMARTCARD_AbortTransmit_IT  HAL_SMARTCARD_AbortTransmit_IT(); the number
 *                                   is the HAL_StatusTypeDef that it returns.
 *   HAL_SMARTCARD_GetState          HAL_SMARTCARD_GetState(); the number is the
 *                                   state that it returns.
 *
 * Notifications: each name stands for the callback of that name, which the
 * driver calls with the handle alone. None of them tells the request or a
 * number of bytes, so each is passed on with 0 and -1.
 *   HAL_SMARTCARD_TxCpltCallback
 *   HAL_SMARTCARD_ErrorCallback
 *   HAL_SMARTCARD_AbortTransmitCpltCallback
 *
 * Calls not made: none. The documentation forbids none of the three calls in
 * the main program, with interrupts masked or in a callback of the driver.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char tx_cplt_callback[] = "HAL_SMARTCARD_TxCpltCallback";
static const char error_callback[] = "HAL_SMARTCARD_ErrorCallback";
static const char abort_transmit_cplt_callback[] = "HAL_SMARTCARD_AbortTransmitCpltCallback";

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

static SMARTCARD_HandleTypeDef smartcard = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 9600,
		.WordLength = SMARTCARD_WORDLENGTH_9B,
		.StopBits = SMARTCARD_STOPBITS_1_5,
		.Parity = SMARTCARD_PARITY_EVEN,
		.Mode = SMARTCARD_MODE_TX,
		.CLKPolarity = SMARTCARD_POLARITY_LOW,
		.CLKPhase = SMARTCARD_PHASE_1EDGE,
		.CLKLastBit = SMARTCARD_LASTBIT_DISABLE,
		.OneBitSampling = SMARTCARD_ONE_BIT_SAMPLE_DISABLE,
		.Prescaler = 1,
		.GuardTime = 0,
		.NACKEnable = SMARTCARD_NACK_DISABLE,
		.TimeOutEnable = SMARTCARD_TIMEOUT_DISABLE,
		.TimeOutValue = 0,
		.BlockLength = 0,
		.AutoRetryCount = 0,
	},
	.AdvancedInit = {
		.AdvFeatureInit = SMARTCARD_ADVFEATURE_NO_INIT,
	},
};

void HAL_SMARTCARD_TxCpltCallback(SMARTCARD_HandleTypeDef *hsmartcard)
{
	core_note(tx_cplt_callback, NULL, -1);
}

void HAL_SMARTCARD_ErrorCallback(SMARTCARD_HandleTypeDef *hsmartcard)
{
	core_note(error_callback, NULL, -1);
}

void HAL_SMARTCARD_AbortTransmitCpltCallback(SMARTCARD_HandleTypeDef *hsmartcard)
{
	core_note(abort_transmit_cplt_callback, NULL, -1);
}

void HAL_SMARTCARD_MspInit(SMARTCARD_HandleTypeDef *hsmartcard)
{
	GPIO_InitTypeDef line = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_OD,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &line);
	HAL_DMA_Init(&dma_tx);
	__HAL_LINKDMA(hsmartcard, hdmatx, dma_tx);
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
	HAL_SMARTCARD_IRQHandler(&smartcard);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_Transmit_DMA(&smartcard, data, (uint16_t)size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_AbortTransmit_IT(&smartcard);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return (int32_t)HAL_SMARTCARD_GetState(&smartcard);
}

const adapter_call adapter_calls[] = {
	transmit_dma,
	abort_transmit_it,
	get_state,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	return HAL_SMARTCARD_Init(&smartcard) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	smartcard.Init.BaudRate = hz;
	return HAL_SMARTCARD_Init(&smartcard) == HAL_OK ? 0 : -1;
}
