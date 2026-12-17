/* STM32Cube HAL smartcard, transmit by DMA: 0 HAL_SMARTCARD_Transmit_DMA,
 * 1 HAL_SMARTCARD_AbortTransmit_IT. USART3 TX on PB10, DMA1 channel 2 request 2. The
 * callbacks name no request and no amount.
 */
#include "../hal.h"

static SMARTCARD_HandleTypeDef port;
static DMA_HandleTypeDef dma;

static int32_t tx(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_Transmit_DMA(&port, data, size);
}

static int32_t tx_abort(uint8_t *data, uint32_t size)
{
	return HAL_SMARTCARD_AbortTransmit_IT(&port);
}

const adapter_call adapter_calls[] = { tx, tx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_SMARTCARD_TxCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('A', HAL_SMARTCARD_AbortTransmitCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('E', HAL_SMARTCARD_ErrorCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_RxCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_AbortCpltCallback, SMARTCARD_HandleTypeDef)
HAL_NOTE('O', HAL_SMARTCARD_AbortReceiveCpltCallback, SMARTCARD_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_USART3_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_OD, GPIO_PULLUP, GPIO_AF7_USART3);
	if (hal_dma(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&port, hdmatx, dma);
	HAL_IRQ(USART3_IRQn, HAL_SMARTCARD_IRQHandler, &port);
	HAL_IRQ(DMA1_Channel2_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	port.Instance = USART3;
	port.Init = (SMARTCARD_InitTypeDef){
		.BaudRate = hz, .WordLength = SMARTCARD_WORDLENGTH_9B,
		.StopBits = SMARTCARD_STOPBITS_1_5, .Parity = SMARTCARD_PARITY_EVEN,
		.Mode = SMARTCARD_MODE_TX, .CLKPolarity = SMARTCARD_POLARITY_LOW,
		.CLKPhase = SMARTCARD_PHASE_1EDGE, .CLKLastBit = SMARTCARD_LASTBIT_DISABLE,
		.OneBitSampling = SMARTCARD_ONE_BIT_SAMPLE_DISABLE, .Prescaler = 10,
		.NACKEnable = SMARTCARD_NACK_DISABLE, .TimeOutEnable = SMARTCARD_TIMEOUT_DISABLE };
	return HAL_SMARTCARD_Init(&port) == HAL_OK ? 0 : -1;
}
