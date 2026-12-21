/* STM32Cube HAL, UART transmission with DMA: 0 HAL_UART_Transmit_DMA,
 * 1 HAL_UART_AbortTransmit_IT, 2 HAL_UART_GetState. Device USART3 with TX on PB10 and
 * DMA1 channel 2. C is HAL_UART_TxCpltCallback, A is HAL_UART_AbortTransmitCpltCallback,
 * E is HAL_UART_ErrorCallback, O is HAL_UART_RxCpltCallback, HAL_UART_AbortCpltCallback
 * or HAL_UART_AbortReceiveCpltCallback; no callback names a request or an amount. Each
 * call returns the return value of the driver.
 *
 * Every call is made: the documentation forbids none of the three at any moment, in a
 * callback or with interrupts masked, and it names no other function for these places.
 */
#include "../hal.h"

static DMA_HandleTypeDef dma;
static UART_HandleTypeDef uart = {
	.Instance = USART3,
	.Init = {
		.WordLength = UART_WORDLENGTH_8B,
		.StopBits = UART_STOPBITS_1,
		.Parity = UART_PARITY_NONE,
		.Mode = UART_MODE_TX,
		.HwFlowCtl = UART_HWCONTROL_NONE,
		.OverSampling = UART_OVERSAMPLING_16,
	},
};

HAL_NOTE('C', HAL_UART_TxCpltCallback, UART_HandleTypeDef)
HAL_NOTE('A', HAL_UART_AbortTransmitCpltCallback, UART_HandleTypeDef)
HAL_NOTE('E', HAL_UART_ErrorCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_RxCpltCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_AbortCpltCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_AbortReceiveCpltCallback, UART_HandleTypeDef)

static int32_t transmit(uint8_t *data, uint32_t size)
{
	return HAL_UART_Transmit_DMA(&uart, data, size);
}

static int32_t abort_transmit(uint8_t *data, uint32_t size)
{
	return HAL_UART_AbortTransmit_IT(&uart);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_UART_GetState(&uart);
}

const adapter_call adapter_calls[] = { transmit, abort_transmit, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&uart, hdmatx, dma);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	HAL_IRQ(USART3_IRQn, HAL_UART_IRQHandler, &uart);
	return adapter_speed(115200); /* until the bench sets the rate */
}

int adapter_speed(uint32_t hz)
{
	uart.Init.BaudRate = hz;
	return HAL_UART_Init(&uart) == HAL_OK ? 0 : -1;
}
