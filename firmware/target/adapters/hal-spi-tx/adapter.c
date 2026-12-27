/* Adapter of the SPI driver of ST's HAL: SPI2 as master, sending by DMA on
 * channel 5 of DMA1.
 *
 * Calls, in the order of the contract:
 *   HAL_SPI_Transmit_DMA  HAL_SPI_Transmit_DMA() with the buffer and the size;
 *                         the HAL status as it is: HAL_OK 0, HAL_ERROR 1,
 *                         HAL_BUSY 2, HAL_TIMEOUT 3.
 *   HAL_SPI_Abort_IT      HAL_SPI_Abort_IT(); the HAL status as it is.
 *   HAL_SPI_GetState      HAL_SPI_GetState(); the state as it is, such as
 *                         HAL_SPI_STATE_READY 1 or HAL_SPI_STATE_BUSY_TX 3.
 *
 * Notifications, each the callback of the driver of that name, given with the
 * buffer 0 and the amount -1, as the callback gets only the handle:
 *   HAL_SPI_TxCpltCallback     HAL_SPI_TxCpltCallback()
 *   HAL_SPI_ErrorCallback      HAL_SPI_ErrorCallback()
 *   HAL_SPI_AbortCpltCallback  HAL_SPI_AbortCpltCallback()
 *
 * Calls not made: none. The documentation forbids none of the three calls at
 * any moment or in any place.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_SPI_TxCpltCallback";
static const char note_error[] = "HAL_SPI_ErrorCallback";
static const char note_abort_cplt[] = "HAL_SPI_AbortCpltCallback";

static SPI_HandleTypeDef spi;
static DMA_HandleTypeDef tx_dma;

void DMA1_Channel5_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&tx_dma);
}

void SPI2_IRQHandler(void)
{
	HAL_SPI_IRQHandler(&spi);
}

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

static int32_t spi_transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Transmit_DMA(&spi, data, (uint16_t)size);
}

static int32_t spi_abort_it(uint8_t *data, uint32_t size)
{
	return HAL_SPI_Abort_IT(&spi);
}

static int32_t spi_get_state(uint8_t *data, uint32_t size)
{
	return HAL_SPI_GetState(&spi);
}

const adapter_call adapter_calls[] = {
	spi_transmit_dma,
	spi_abort_it,
	spi_get_state,
};

const unsigned adapter_call_count =
	sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	GPIO_InitTypeDef sck_pin = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLDOWN,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF5_SPI2,
	};
	GPIO_InitTypeDef mosi_pin = {
		.Pin = GPIO_PIN_15,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF5_SPI2,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_SPI2_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &sck_pin);
	HAL_GPIO_Init(GPIOB, &mosi_pin);

	tx_dma.Instance = DMA1_Channel5;
	tx_dma.Init = (DMA_InitTypeDef){
		.Request = DMA_REQUEST_1,
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	};
	if (HAL_DMA_Init(&tx_dma) != HAL_OK)
		return -1;
	__HAL_LINKDMA(&spi, hdmatx, tx_dma);

	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
	HAL_NVIC_SetPriority(SPI2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(SPI2_IRQn);

	spi.Instance = SPI2;
	spi.Init = (SPI_InitTypeDef){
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
	};
	return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	static const uint32_t prescalers[] = {
		SPI_BAUDRATEPRESCALER_2,
		SPI_BAUDRATEPRESCALER_4,
		SPI_BAUDRATEPRESCALER_8,
		SPI_BAUDRATEPRESCALER_16,
		SPI_BAUDRATEPRESCALER_32,
		SPI_BAUDRATEPRESCALER_64,
		SPI_BAUDRATEPRESCALER_128,
		SPI_BAUDRATEPRESCALER_256,
	};
	uint32_t pclk = HAL_RCC_GetPCLK1Freq();
	unsigned int i;

	for (i = 0; i < sizeof(prescalers) / sizeof(prescalers[0]); i++) {
		uint32_t divider = 2u << i;

		if (pclk % divider == 0 && pclk / divider == hz) {
			spi.Init.BaudRatePrescaler = prescalers[i];
			return HAL_SPI_Init(&spi) == HAL_OK ? 0 : -1;
		}
	}
	return -1;
}
