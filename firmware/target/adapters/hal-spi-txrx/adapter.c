/* STM32Cube HAL SPI, both directions with DMA: 0 HAL_SPI_TransmitReceive_DMA,
 * 1 HAL_SPI_Abort_IT, 2 HAL_SPI_GetState. Device SPI2, clock on PB10, data out on PB15,
 * DMA1 channel 5 for transmit and channel 4 for receive. C is HAL_SPI_TxRxCpltCallback,
 * A is HAL_SPI_AbortCpltCallback, E is HAL_SPI_ErrorCallback, O is HAL_SPI_TxCpltCallback
 * or HAL_SPI_RxCpltCallback; they name neither a request nor an amount. Each call returns
 * the return value of the driver.
 *
 * Not made: nothing. The documentation forbids none of the three calls at any moment or
 * in any place.
 */
#include "../hal.h"

static SPI_HandleTypeDef spi;
static DMA_HandleTypeDef dma_tx;
static DMA_HandleTypeDef dma_rx;
static uint8_t received[ADAPTER_SIZE_MAX]; /* by all requests; nobody reads it */

HAL_NOTE('C', HAL_SPI_TxRxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('A', HAL_SPI_AbortCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('E', HAL_SPI_ErrorCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_TxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_RxCpltCallback, SPI_HandleTypeDef)

static int32_t transmit_receive(uint8_t *data, uint32_t size)
{
	return HAL_SPI_TransmitReceive_DMA(&spi, data, received, size);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Abort_IT(&spi);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_SPI_GetState(&spi);
}

const adapter_call adapter_calls[] = { transmit_receive, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

/* The first HAL_SPI_Init calls it. It returns nothing: a DMA handle that it has not linked
 * tells adapter_init that the channel could not be set up.
 */
void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	__HAL_RCC_SPI2_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLDOWN, GPIO_AF5_SPI2);
	hal_pins(GPIOB, GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF5_SPI2);
	if (hal_dma(&dma_tx, DMA1_Channel5, DMA_REQUEST_1, DMA_MEMORY_TO_PERIPH, 1) == 0) {
		__HAL_LINKDMA(hspi, hdmatx, dma_tx);
	}
	if (hal_dma(&dma_rx, DMA1_Channel4, DMA_REQUEST_1, DMA_PERIPH_TO_MEMORY, 1) == 0) {
		__HAL_LINKDMA(hspi, hdmarx, dma_rx);
	}
	HAL_IRQ(DMA1_Channel5_IRQn, HAL_DMA_IRQHandler, &dma_tx);
	HAL_IRQ(DMA1_Channel4_IRQn, HAL_DMA_IRQHandler, &dma_rx);
	HAL_IRQ(SPI2_IRQn, HAL_SPI_IRQHandler, &spi);
}

int adapter_init(void)
{
	spi.Instance = SPI2;
	spi.Init = (SPI_InitTypeDef){ /* adapter_speed adds the prescaler */
		.Mode = SPI_MODE_MASTER,
		.Direction = SPI_DIRECTION_2LINES,
		.DataSize = SPI_DATASIZE_8BIT,
		.CLKPolarity = SPI_POLARITY_LOW,
		.CLKPhase = SPI_PHASE_1EDGE,
		.NSS = SPI_NSS_SOFT,
		.FirstBit = SPI_FIRSTBIT_MSB,
		.TIMode = SPI_TIMODE_DISABLE,
		.CRCCalculation = SPI_CRCCALCULATION_DISABLE,
		.CRCPolynomial = 7, /* not used, but it must be odd */
		.CRCLength = SPI_CRC_LENGTH_DATASIZE,
		.NSSPMode = SPI_NSS_PULSE_DISABLE,
	};
	if (adapter_speed(312500) != 0 || spi.hdmatx == NULL || spi.hdmarx == NULL) {
		return -1;
	}
	return 0;
}

int adapter_speed(uint32_t hz)
{
	switch (hz) {
	case 312500:
		spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;
		break;
	case 625000:
		spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128;
		break;
	default:
		return -1;
	}
	return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
}
