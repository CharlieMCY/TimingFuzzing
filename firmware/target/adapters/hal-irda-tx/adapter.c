/* STM32Cube HAL IrDA, transmit by DMA: 0 HAL_IRDA_Transmit_DMA,
 * 1 HAL_IRDA_AbortTransmit_IT. USART3 TX on PB10, DMA1 channel 2 request 2. The
 * callbacks name no request and no amount.
 */
#include "../hal.h"

static IRDA_HandleTypeDef port;
static DMA_HandleTypeDef dma;

static int32_t tx(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_Transmit_DMA(&port, data, size);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_AbortTransmit_IT(&port);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_IRDA_TxCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('A', HAL_IRDA_AbortTransmitCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('E', HAL_IRDA_ErrorCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_RxCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_AbortCpltCallback, IRDA_HandleTypeDef)
HAL_NOTE('O', HAL_IRDA_AbortReceiveCpltCallback, IRDA_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&port, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_IRDA_IRQHandler, &port);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	port.Instance = USART3;
	port.Init = (IRDA_InitTypeDef){ .BaudRate = hz, .WordLength = IRDA_WORDLENGTH_8B,
					.Parity = IRDA_PARITY_NONE, .Mode = IRDA_MODE_TX,
					.Prescaler = 1, .PowerMode = IRDA_POWERMODE_NORMAL };
	return HAL_IRDA_Init(&port) == HAL_OK ? 0 : -1;
}
