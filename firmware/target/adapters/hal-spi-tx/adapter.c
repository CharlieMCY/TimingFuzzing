/* Adapter of the SPI driver of ST's HAL for SPI2 as a master that sends by DMA (DMA1 channel 5),
 * with its clock on PB10 and its data output on PB15.
 *
 * Calls, in the order of the contract; each returns the value of its HAL function as it is:
 *   HAL_SPI_Transmit_DMA(&spi, data, size)  HAL_StatusTypeDef: HAL_OK 0, HAL_ERROR 1, HAL_BUSY 2,
 *                                           HAL_TIMEOUT 3
 *   HAL_SPI_Abort_IT(&spi)                  HAL_StatusTypeDef
 *   HAL_SPI_GetState(&spi)                  HAL_SPI_StateTypeDef: HAL_SPI_STATE_RESET 0 to
 *                                           HAL_SPI_STATE_ABORT 7
 *
 * Each name of a notification is the HAL callback of that name, which the adapter defines in place
 * of the weak one: HAL_SPI_TxCpltCallback, HAL_SPI_ErrorCallback and HAL_SPI_AbortCpltCallback.
 * A callback gets only the handle, which names neither a request nor a number of data units, and
 * passes NULL and -1.
 *
 * Every call is made in every place: the documentation forbids none of them in a callback or with
 * interrupts masked, and says of none that it can block.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_SPI_TxCpltCallback";
static const char note_error[] = "HAL_SPI_ErrorCallback";
static const char note_abort_cplt[] = "HAL_SPI_AbortCpltCallback";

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

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_tx_cplt, NULL, -1);
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_error, NULL, -1);
}

void HAL_SPI_AbortCpltCallback(SPI_HandleTypeDef *hspi)
{
	core_note(note_abort_cplt, NULL, -1);
}

void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	GPIO_InitTypeDef pin = {
		.Mode = GPIO_MODE_AF_PP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF5_SPI2,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_SPI2_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();

	pin.Pin = GPIO_PIN_10; /* clock, rests low */
	pin.Pull = GPIO_PULLDOWN;
	HAL_GPIO_Init(GPIOB, &pin);
	pin.Pin = GPIO_PIN_15; /* data output, rests high */
	pin.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOB, &pin);

	HAL_DMA_Init(&dma_tx);
	__HAL_LINKDMA(hspi, hdmatx, dma_tx);

	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
	HAL_NVIC_SetPriority(SPI2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(SPI2_IRQn);
}

void DMA1_Channel5_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void SPI2_IRQHandler(void)
{
	HAL_SPI_IRQHandler(&spi);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Transmit_DMA(&spi, data, (uint16_t)size);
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
	transmit_dma,
	abort_it,
	get_state,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
}

/* The clock rate is PCLK1 divided by 2, 4, 8 ... or 256; any other rate is not set. */
int adapter_speed(uint32_t hz)
{
	static const uint32_t prescalers[] = {
		SPI_BAUDRATEPRESCALER_2, SPI_BAUDRATEPRESCALER_4, SPI_BAUDRATEPRESCALER_8,
		SPI_BAUDRATEPRESCALER_16, SPI_BAUDRATEPRESCALER_32, SPI_BAUDRATEPRESCALER_64,
		SPI_BAUDRATEPRESCALER_128, SPI_BAUDRATEPRESCALER_256,
	};
	uint32_t pclk = HAL_RCC_GetPCLK1Freq();
	unsigned i;

	for (i = 0; i < sizeof(prescalers) / sizeof(prescalers[0]); i++) {
		if ((uint64_t)hz << (i + 1) == pclk) {
			spi.Init.BaudRatePrescaler = prescalers[i];
			return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
		}
	}
	return -1;
}
