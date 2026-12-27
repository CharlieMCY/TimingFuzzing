/* Adapter of the SPI driver of ST's HAL: HAL_SPI_TransmitReceive_DMA() on SPI2.
 *
 * Calls, in the order of the contract:
 *   HAL_SPI_TransmitReceive_DMA  HAL_SPI_TransmitReceive_DMA(), which sends the
 *                                `size` bytes of the buffer and receives as
 *                                many into a buffer of the adapter
 *   HAL_SPI_Abort_IT             HAL_SPI_Abort_IT()
 *   HAL_SPI_GetState             HAL_SPI_GetState()
 * Each returns the code that the function returns: a HAL_StatusTypeDef, and
 * for HAL_SPI_GetState() a HAL_SPI_StateTypeDef.
 *
 * Notifications, each the callback of the same name; a callback gets only the
 * handle, so each passes NULL and -1:
 *   HAL_SPI_TxRxCpltCallback
 *   HAL_SPI_ErrorCallback
 *   HAL_SPI_AbortCpltCallback
 *
 * Calls not made: none. The documentation forbids none of the three calls at
 * any moment or in any place.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char txrx_cplt_callback[] = "HAL_SPI_TxRxCpltCallback";
static const char error_callback[] = "HAL_SPI_ErrorCallback";
static const char abort_cplt_callback[] = "HAL_SPI_AbortCpltCallback";

static DMA_HandleTypeDef dma_tx = {
	.Instance = DMA1_Channel5,
	.Init = {
		.Request = DMA_REQUEST_1,
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

static DMA_HandleTypeDef dma_rx = {
	.Instance = DMA1_Channel4,
	.Init = {
		.Request = DMA_REQUEST_1,
		.Direction = DMA_PERIPH_TO_MEMORY,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_HIGH,
	},
};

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
		.CRCPolynomial = 7,
		.CRCLength = SPI_CRC_LENGTH_DATASIZE,
		.NSSPMode = SPI_NSS_PULSE_DISABLE,
	},
};

static uint8_t received[ADAPTER_SIZE_MAX];

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(txrx_cplt_callback, NULL, -1);
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
	core_note(error_callback, NULL, -1);
}

void HAL_SPI_AbortCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(abort_cplt_callback, NULL, -1);
}

static int32_t transmit_receive_dma(uint8_t *data, uint32_t size)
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

const adapter_call adapter_calls[] = { transmit_receive_dma, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

void DMA1_Channel4_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_rx);
}

void DMA1_Channel5_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void SPI2_IRQHandler(void)
{
	HAL_SPI_IRQHandler(&spi);
}

void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	GPIO_InitTypeDef clock_pin = { .Pin = GPIO_PIN_10, .Mode = GPIO_MODE_AF_PP,
				       .Pull = GPIO_PULLDOWN, .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
				       .Alternate = GPIO_AF5_SPI2 };
	GPIO_InitTypeDef data_pin = { .Pin = GPIO_PIN_15, .Mode = GPIO_MODE_AF_PP,
				      .Pull = GPIO_PULLUP, .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
				      .Alternate = GPIO_AF5_SPI2 };

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_SPI2_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &clock_pin);
	HAL_GPIO_Init(GPIOB, &data_pin);
	if (HAL_DMA_Init(&dma_tx) != HAL_OK || HAL_DMA_Init(&dma_rx) != HAL_OK)
		return;
	__HAL_LINKDMA(hspi, hdmatx, dma_tx);
	__HAL_LINKDMA(hspi, hdmarx, dma_rx);
	HAL_NVIC_SetPriority(DMA1_Channel4_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);
	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
	HAL_NVIC_SetPriority(SPI2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(SPI2_IRQn);
}

int adapter_init(void)
{
	if (HAL_SPI_Init(&spi) != HAL_OK || !spi.hdmatx || !spi.hdmarx)
		return -1;
	return 0;
}

int adapter_speed(uint32_t hz)
{
	static const uint32_t prescalers[] = {
		SPI_BAUDRATEPRESCALER_2, SPI_BAUDRATEPRESCALER_4, SPI_BAUDRATEPRESCALER_8,
		SPI_BAUDRATEPRESCALER_16, SPI_BAUDRATEPRESCALER_32, SPI_BAUDRATEPRESCALER_64,
		SPI_BAUDRATEPRESCALER_128, SPI_BAUDRATEPRESCALER_256,
	};
	uint32_t pclk = HAL_RCC_GetPCLK1Freq();
	unsigned int i;

	for (i = 0; i < sizeof(prescalers) / sizeof(prescalers[0]); i++) {
		if ((uint64_t)hz << (i + 1) == pclk) {
			spi.Init.BaudRatePrescaler = prescalers[i];
			return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
		}
	}
	return -1;
}
