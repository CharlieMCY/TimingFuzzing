/* STM32Cube HAL USART (synchronous), transmit by DMA: 0 HAL_USART_Transmit_DMA,
 * 1 HAL_USART_Abort_IT. USART3 TX on PB10, DMA1 channel 2 request 2. The
 * callbacks name no request and no amount.
 */
#include "../hal.h"

static USART_HandleTypeDef port;
static DMA_HandleTypeDef dma;

static int32_t tx(uint8_t *data, uint32_t size)
{
	return HAL_USART_Transmit_DMA(&port, data, size);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return HAL_USART_Abort_IT(&port);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_USART_TxCpltCallback, USART_HandleTypeDef)
HAL_NOTE('A', HAL_USART_AbortCpltCallback, USART_HandleTypeDef)
HAL_NOTE('E', HAL_USART_ErrorCallback, USART_HandleTypeDef)
HAL_NOTE('O', HAL_USART_RxCpltCallback, USART_HandleTypeDef)
HAL_NOTE('O', HAL_USART_TxRxCpltCallback, USART_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&port, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_USART_IRQHandler, &port);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	port.Instance = USART3;
	port.Init = (USART_InitTypeDef){ .BaudRate = hz, .WordLength = USART_WORDLENGTH_8B,
					 .StopBits = USART_STOPBITS_1, .Parity = USART_PARITY_NONE,
					 .Mode = USART_MODE_TX, .CLKPolarity = USART_POLARITY_LOW,
					 .CLKPhase = USART_PHASE_1EDGE,
					 .CLKLastBit = USART_LASTBIT_DISABLE };
	return HAL_USART_Init(&port) == HAL_OK ? 0 : -1;
}
