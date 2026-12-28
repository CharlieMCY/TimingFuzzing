/* Adapter of ST's HAL SPI driver: SPI2 as master, transfers with DMA.
 *
 * Calls, each on the handle of SPI2 and each returning the value of the
 * function as it is:
 *   HAL_SPI_TransmitReceive_DMA  HAL_SPI_TransmitReceive_DMA() with the
 *                                buffer of the request as the data to
 *                                transmit and a buffer of the adapter for
 *                                the data received; a HAL_StatusTypeDef.
 *   HAL_SPI_Abort_IT             HAL_SPI_Abort_IT(); a HAL_StatusTypeDef.
 *   HAL_SPI_GetState             HAL_SPI_GetState(); a HAL_SPI_StateTypeDef.
 *
 * Notifications, each passed on with no buffer and no amount:
 *   HAL_SPI_TxRxCpltCallback     the callback HAL_SPI_TxRxCpltCallback()
 *   HAL_SPI_ErrorCallback        the callback HAL_SPI_ErrorCallback()
 *   HAL_SPI_AbortCpltCallback    the callback HAL_SPI_AbortCpltCallback()
 *
 * Every call is made in every place.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_txrx_cplt[] = "HAL_SPI_TxRxCpltCallback";
static const char note_error[] = "HAL_SPI_ErrorCallback";
static const char note_abort_cplt[] = "HAL_SPI_AbortCpltCallback";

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
		.NSSPMode = SPI_NSS_PULSE_DISABLE,
	},
};

static uint8_t received[ADAPTER_SIZE_MAX];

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

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_txrx_cplt, 0, -1);
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_error, 0, -1);
}

void HAL_SPI_AbortCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_abort_cplt, 0, -1);
}

void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	GPIO_InitTypeDef sck = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLDOWN,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF5_SPI2,
	};
	GPIO_InitTypeDef mosi = {
		.Pin = GPIO_PIN_15,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF5_SPI2,
	};

	__HAL_RCC_SPI2_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &sck);
	HAL_GPIO_Init(GPIOB, &mosi);
	HAL_DMA_Init(&dma_rx);
	__HAL_LINKDMA(hspi, hdmarx, dma_rx);
	HAL_DMA_Init(&dma_tx);
	__HAL_LINKDMA(hspi, hdmatx, dma_tx);
	HAL_NVIC_SetPriority(DMA1_Channel4_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);
	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
	HAL_NVIC_SetPriority(SPI2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(SPI2_IRQn);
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

const adapter_call adapter_calls[] = {
	transmit_receive_dma,
	abort_it,
	get_state,
};

const unsigned int adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	static const uint32_t prescalers[] = {
		SPI_BAUDRATEPRESCALER_2, SPI_BAUDRATEPRESCALER_4,
		SPI_BAUDRATEPRESCALER_8, SPI_BAUDRATEPRESCALER_16,
		SPI_BAUDRATEPRESCALER_32, SPI_BAUDRATEPRESCALER_64,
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
