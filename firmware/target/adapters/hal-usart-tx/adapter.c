/* USART of the STM32Cube HAL, sending by DMA: 0 HAL_USART_Transmit_DMA,
 * 1 HAL_USART_Abort_IT, 2 HAL_USART_GetState. Device USART3. C is
 * HAL_USART_TxCpltCallback, A is HAL_USART_AbortCpltCallback, E is
 * HAL_USART_ErrorCallback, O is HAL_USART_RxCpltCallback or
 * HAL_USART_TxRxCpltCallback; none of them names a request or an amount. Each call
 * returns the return value of the driver: 0 and 1 the HAL status, 2 the state of the
 * handle.
 *
 * Not made: none. The documentation forbids none of these calls at any moment or in
 * any place.
 */
#include "../hal.h"

static DMA_HandleTypeDef dma;
static USART_HandleTypeDef usart = {
	.Instance = USART3,
	.Init = {
		.WordLength = USART_WORDLENGTH_8B,
		.StopBits = USART_STOPBITS_1,
		.Parity = USART_PARITY_NONE,
		.Mode = USART_MODE_TX,
		.CLKPolarity = USART_POLARITY_LOW,
		.CLKPhase = USART_PHASE_1EDGE,
		.CLKLastBit = USART_LASTBIT_DISABLE,
	},
};

HAL_NOTE('C', HAL_USART_TxCpltCallback, USART_HandleTypeDef)
HAL_NOTE('A', HAL_USART_AbortCpltCallback, USART_HandleTypeDef)
HAL_NOTE('E', HAL_USART_ErrorCallback, USART_HandleTypeDef)
HAL_NOTE('O', HAL_USART_RxCpltCallback, USART_HandleTypeDef)
HAL_NOTE('O', HAL_USART_TxRxCpltCallback, USART_HandleTypeDef)

static int32_t transmit(uint8_t *data, uint32_t size)
{
	return HAL_USART_Transmit_DMA(&usart, data, size);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_USART_Abort_IT(&usart);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_USART_GetState(&usart);
}

const adapter_call adapter_calls[] = { transmit, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	/* TX only: the clock output has no pin. */
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&usart, hdmatx, dma);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	HAL_IRQ(USART3_IRQn, HAL_USART_IRQHandler, &usart);
	/* HAL_USART_Init needs a rate: this one holds until the bench sets its own. */
	return adapter_speed(115200);
}

int adapter_speed(uint32_t hz)
{
	usart.Init.BaudRate = hz;
	return HAL_USART_Init(&usart) == HAL_OK ? 0 : -1;
}
