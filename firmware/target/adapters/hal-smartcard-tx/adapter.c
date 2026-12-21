/* Smartcard driver of the STM32Cube HAL, transmission by DMA:
 * 0 HAL_SMARTCARD_Transmit_DMA, 1 HAL_SMARTCARD_AbortTransmit_IT,
 * 2 HAL_SMARTCARD_GetState. Device USART3, TX on PB10, DMA1 channel 2.
 *
 * C is HAL_SMARTCARD_TxCpltCallback, A is HAL_SMARTCARD_AbortTransmitCpltCallback,
 * E is HAL_SMARTCARD_ErrorCallback, O is any other end callback of the driver:
 * HAL_SMARTCARD_RxCpltCallback, HAL_SMARTCARD_AbortCpltCallback and
 * HAL_SMARTCARD_AbortReceiveCpltCallback. A callback is given the handle and nothing
 * about a request or an amount, so every note passes NULL and -1.
 *
 * Each call returns the return value of the driver: 0 and 1 a HAL_StatusTypeDef, 2 a
 * HAL_SMARTCARD_StateTypeDef.
 *
 * Not made: none. The documentation forbids none of these calls, at no moment and in
 * no place, so each is always passed on.
 */
#include "../hal.h"

static DMA_HandleTypeDef dma;
static SMARTCARD_HandleTypeDef smartcard = {
	.Instance = USART3,
	.Init = {
		.WordLength = SMARTCARD_WORDLENGTH_9B,
		.StopBits = SMARTCARD_STOPBITS_1_5,
		.Parity = SMARTCARD_PARITY_EVEN,
		.Mode = SMARTCARD_MODE_TX,
		.CLKPolarity = SMARTCARD_POLARITY_LOW,
		.CLKPhase = SMARTCARD_PHASE_1EDGE,
		.CLKLastBit = SMARTCARD_LASTBIT_DISABLE,
		.OneBitSampling = SMARTCARD_ONE_BIT_SAMPLE_DISABLE,
		.Prescaler = 10,
		.NACKEnable = SMARTCARD_NACK_DISABLE,
		.TimeOutEnable = SMARTCARD_TIMEOUT_DISABLE,
	},
};

HAL_NOTE('C', HAL_SMARTCARD_TxCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('A', HAL_SMARTCARD_AbortTransmitCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('E', HAL_SMARTCARD_ErrorCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_RxCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_AbortCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_AbortReceiveCpltCallback, SMARTCARD_HandleTypeDef)

static int32_t transmit(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_Transmit_DMA(&smartcard, data, size);
}

static int32_t abort_transmit(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_AbortTransmit_IT(&smartcard);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_GetState(&smartcard);
}

const adapter_call adapter_calls[] = { transmit, abort_transmit, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_OD, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&smartcard, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_SMARTCARD_IRQHandler, &smartcard);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	/* The driver needs a rate to start with, and the set-up names none. */
	return adapter_speed(115200);
}

int adapter_speed(uint32_t hz)
{
	smartcard.Init.BaudRate = hz;
	return HAL_SMARTCARD_Init(&smartcard) == HAL_OK ? 0 : -1;
}
