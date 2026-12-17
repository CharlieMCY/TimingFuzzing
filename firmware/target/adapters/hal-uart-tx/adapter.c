/* STM32Cube HAL UART, transmit by DMA: 0 HAL_UART_Transmit_DMA,
 * 1 HAL_UART_AbortTransmit_IT. USART3 TX on PB10, DMA1 channel 2 request 2. The
 * callbacks name no request and no amount.
 */
#include "../hal.h"

static UART_HandleTypeDef port;
static DMA_HandleTypeDef dma;

static int32_t tx(uint8_t *data, uint32_t size)
{
	return HAL_UART_Transmit_DMA(&port, data, size);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return HAL_UART_AbortTransmit_IT(&port);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_UART_TxCpltCallback, UART_HandleTypeDef)
HAL_NOTE('A', HAL_UART_AbortTransmitCpltCallback, UART_HandleTypeDef)
HAL_NOTE('E', HAL_UART_ErrorCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_RxCpltCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_AbortCpltCallback, UART_HandleTypeDef)
HAL_NOTE('O', HAL_UART_AbortReceiveCpltCallback, UART_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&port, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_UART_IRQHandler, &port);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	port.Instance = USART3;
	port.Init = (UART_InitTypeDef){ .BaudRate = hz, .WordLength = UART_WORDLENGTH_8B,
					.StopBits = UART_STOPBITS_1, .Parity = UART_PARITY_NONE,
					.Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
					.OverSampling = UART_OVERSAMPLING_16 };
	return HAL_UART_Init(&port) == HAL_OK ? 0 : -1;
}
