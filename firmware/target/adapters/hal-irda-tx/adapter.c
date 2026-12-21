/* STM32Cube HAL, IrDA transmission by DMA: 0 HAL_IRDA_Transmit_DMA,
 * 1 HAL_IRDA_AbortTransmit_IT, 2 HAL_IRDA_GetState. Device USART3, TX on PB10, DMA1
 * channel 2. C is HAL_IRDA_TxCpltCallback, A is HAL_IRDA_AbortTransmitCpltCallback, E is
 * HAL_IRDA_ErrorCallback, O is HAL_IRDA_RxCpltCallback, HAL_IRDA_AbortCpltCallback or
 * HAL_IRDA_AbortReceiveCpltCallback; none of them names a request or an amount. Each call
 * returns the return value of the driver.
 *
 * Not made: none. The documentation says nothing against any of these calls while a
 * transmission runs, in a callback or with interrupts masked. "While receiving data,
 * transmission should be avoided" does not apply, because nothing is received.
 */
#include "../hal.h"

static DMA_HandleTypeDef dma;
static IRDA_HandleTypeDef irda = {
	.Instance = USART3,
	.Init = {
		.WordLength = IRDA_WORDLENGTH_8B,
		.Parity = IRDA_PARITY_NONE,
		.Mode = IRDA_MODE_TX,
		.Prescaler = 1,
		.PowerMode = IRDA_POWERMODE_NORMAL,
	},
};

HAL_NOTE('C', HAL_IRDA_TxCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('A', HAL_IRDA_AbortTransmitCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('E', HAL_IRDA_ErrorCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_RxCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_AbortCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_AbortReceiveCpltCallback, IRDA_HandleTypeDef)

static int32_t transmit(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_Transmit_DMA(&irda, data, size);
}

static int32_t abort_transmit(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_AbortTransmit_IT(&irda);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_GetState(&irda);
}

const adapter_call adapter_calls[] = { transmit, abort_transmit, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLDOWN, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&irda, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_IRDA_IRQHandler, &irda);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	return adapter_speed(115200); /* a first rate, until the bench sets its own */
}

int adapter_speed(uint32_t hz)
{
	irda.Init.BaudRate = hz;
	return HAL_IRDA_Init(&irda) == HAL_OK ? 0 : -1;
}
