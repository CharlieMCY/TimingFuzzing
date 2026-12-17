/* STM32Cube HAL SPI, controller, transmit and receive by DMA: 0 HAL_SPI_TransmitReceive_DMA,
 * 1 HAL_SPI_Abort_IT. SPI2 on PB13 and PB15, nothing connected; DMA1 channels 5 and 4 request 1.
 * The callbacks name no request and no amount.
 */
#include "../hal.h"

static SPI_HandleTypeDef spi;
static DMA_HandleTypeDef dma, dma_rx;
static uint8_t received[ADAPTER_SIZE_MAX];

static int32_t transfer(uint8_t *data, uint32_t size)
{
	return HAL_SPI_TransmitReceive_DMA(&spi, data, received, size);
}

static int32_t transfer_abort(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Abort_IT(&spi);
}

const adapter_call adapter_calls[] = { transfer, transfer_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_SPI_TxRxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('A', HAL_SPI_AbortCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('E', HAL_SPI_ErrorCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_TxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_RxCpltCallback, SPI_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_SPI2_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_13 | GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_AF5_SPI2);
	if (hal_dma(&dma, DMA1_Channel5, DMA_REQUEST_1, DMA_MEMORY_TO_PERIPH, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&spi, hdmatx, dma);
	HAL_IRQ(SPI2_IRQn, HAL_SPI_IRQHandler, &spi);
	HAL_IRQ(DMA1_Channel5_IRQn, HAL_DMA_IRQHandler, &dma);
	if (hal_dma(&dma_rx, DMA1_Channel4, DMA_REQUEST_1, DMA_PERIPH_TO_MEMORY, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&spi, hdmarx, dma_rx);
	HAL_IRQ(DMA1_Channel4_IRQn, HAL_DMA_IRQHandler, &dma_rx);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	spi.Instance = SPI2;
	spi.Init = (SPI_InitTypeDef){ .Mode = SPI_MODE_MASTER, .Direction = SPI_DIRECTION_2LINES,
				      .DataSize = SPI_DATASIZE_8BIT, .CLKPolarity = SPI_POLARITY_LOW,
				      .CLKPhase = SPI_PHASE_1EDGE, .NSS = SPI_NSS_SOFT,
				      .BaudRatePrescaler = hz == 312500 ? SPI_BAUDRATEPRESCALER_256
									: SPI_BAUDRATEPRESCALER_32,
				      .FirstBit = SPI_FIRSTBIT_MSB, .TIMode = SPI_TIMODE_DISABLE,
				      .CRCCalculation = SPI_CRCCALCULATION_DISABLE, .CRCPolynomial = 7,
				      .NSSPMode = SPI_NSS_PULSE_DISABLE };
	return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
}
