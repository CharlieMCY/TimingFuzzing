/* SPI of the STM32Cube HAL, transmit with DMA: 0 HAL_SPI_Transmit_DMA,
 * 1 HAL_SPI_Abort_IT, 2 HAL_SPI_GetState. Device SPI2. C is HAL_SPI_TxCpltCallback,
 * A is HAL_SPI_AbortCpltCallback, E is HAL_SPI_ErrorCallback, O is
 * HAL_SPI_RxCpltCallback or HAL_SPI_TxRxCpltCallback; no callback names a request or
 * an amount. Each call returns the return value of the driver: 0 and 1 the HAL status,
 * 2 the state.
 *
 * Every call is made, also in callbacks and with interrupts masked: the documentation
 * forbids none of them at any moment or in any place.
 */
#include "../hal.h"

static DMA_HandleTypeDef tx_dma;
static SPI_HandleTypeDef spi = {
	.Instance = SPI2,
	.Init = {
		.Mode = SPI_MODE_MASTER,
		.Direction = SPI_DIRECTION_2LINES,
		.DataSize = SPI_DATASIZE_8BIT,
		.CLKPolarity = SPI_POLARITY_LOW,
		.CLKPhase = SPI_PHASE_1EDGE,
		.NSS = SPI_NSS_SOFT,
		.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256,
		.FirstBit = SPI_FIRSTBIT_MSB,
		.TIMode = SPI_TIMODE_DISABLE,
		.CRCCalculation = SPI_CRCCALCULATION_DISABLE,
		.CRCPolynomial = 7, /* must be odd; not used without CRC */
		.CRCLength = SPI_CRC_LENGTH_DATASIZE,
		.NSSPMode = SPI_NSS_PULSE_DISABLE,
	},
};

HAL_NOTE('C', HAL_SPI_TxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('A', HAL_SPI_AbortCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('E', HAL_SPI_ErrorCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_RxCpltCallback, SPI_HandleTypeDef)
HAL_NOTE('O', HAL_SPI_TxRxCpltCallback, SPI_HandleTypeDef)

static int32_t transmit(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Transmit_DMA(&spi, data, size);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Abort_IT(&spi);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_SPI_GetState(&spi);
}

const adapter_call adapter_calls[] = { transmit, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

/* HAL_SPI_Init calls it for a handle that is not initialised yet. */
void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	__HAL_RCC_SPI2_CLK_ENABLE();
	hal_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_PULLDOWN, GPIO_AF5_SPI2);
	hal_pins(GPIOB, GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_PULLUP, GPIO_AF5_SPI2);
	if (hal_dma(&tx_dma, DMA1_Channel5, DMA_REQUEST_1, DMA_MEMORY_TO_PERIPH, 1) == 0) {
		__HAL_LINKDMA(hspi, hdmatx, tx_dma);
	}
	HAL_IRQ(DMA1_Channel5_IRQn, HAL_DMA_IRQHandler, &tx_dma);
	HAL_IRQ(SPI2_IRQn, HAL_SPI_IRQHandler, &spi);
}

int adapter_init(void)
{
	if (adapter_speed(312500) != 0) {
		return -1;
	}
	return spi.hdmatx != NULL ? 0 : -1; /* linked only if the DMA channel is ready */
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
