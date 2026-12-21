/* The code that the SPI driver of the pack CMSIS-Driver_STM32 expects from
 * STM32CubeMX, written by hand for the bench (MX_Device.h in this folder): the
 * handle hspi2, its first set-up, the pins, the DMA channels and the
 * interrupts. SPI2 has its clock on PB10 and its output on PB15; nothing is
 * connected to the input, and its pin is not set up. DMA1 channel 4 receives
 * and channel 5 transmits, both with request 1.
 *
 * The pulls hold the pins at the levels at which the observer takes them to
 * rest, also while the HAL has switched SPI2 off: the clock low, the data high.
 */
#include "stm32l4xx_hal.h"

SPI_HandleTypeDef hspi2;
static DMA_HandleTypeDef hdma_spi2_rx, hdma_spi2_tx;

static void pins(uint32_t mode)
{
	GPIO_InitTypeDef init = { .Pin = GPIO_PIN_10, .Mode = mode, .Pull = GPIO_PULLDOWN,
				  .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF5_SPI2 };

	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &init);
	init.Pin = GPIO_PIN_15;
	init.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOB, &init);
}

static void dma(DMA_HandleTypeDef *channel, DMA_Channel_TypeDef *instance, uint32_t direction)
{
	channel->Instance = instance;
	channel->Init = (DMA_InitTypeDef){ .Request = DMA_REQUEST_1, .Direction = direction,
					   .PeriphInc = DMA_PINC_DISABLE, .MemInc = DMA_MINC_ENABLE,
					   .PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
					   .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL,
					   .Priority = DMA_PRIORITY_LOW };
	(void)HAL_DMA_Init(channel);
}

/* The HAL calls it from HAL_SPI_Init when the handle is new or was switched off. */
void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
	if (hspi->Instance != SPI2) {
		return;
	}
	__HAL_RCC_SPI2_CLK_ENABLE();
	pins(GPIO_MODE_AF_PP);

	dma(&hdma_spi2_rx, DMA1_Channel4, DMA_PERIPH_TO_MEMORY);
	__HAL_LINKDMA(hspi, hdmarx, hdma_spi2_rx);
	dma(&hdma_spi2_tx, DMA1_Channel5, DMA_MEMORY_TO_PERIPH);
	__HAL_LINKDMA(hspi, hdmatx, hdma_spi2_tx);

	HAL_NVIC_SetPriority(SPI2_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(SPI2_IRQn);
}

/* The HAL calls it from HAL_SPI_DeInit. */
void HAL_SPI_MspDeInit(SPI_HandleTypeDef *hspi)
{
	if (hspi->Instance != SPI2) {
		return;
	}
	__HAL_RCC_SPI2_CLK_DISABLE();
	pins(GPIO_MODE_INPUT);
	(void)HAL_DMA_DeInit(hspi->hdmarx);
	(void)HAL_DMA_DeInit(hspi->hdmatx);
	HAL_NVIC_DisableIRQ(SPI2_IRQn);
}

void SPI2_IRQHandler(void)
{
	HAL_SPI_IRQHandler(&hspi2);
}

void DMA1_Channel4_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&hdma_spi2_rx);
}

void DMA1_Channel5_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&hdma_spi2_tx);
}

/* MX_DMA_Init and MX_SPI2_Init of a generated program: full duplex master, mode
 * 0, 8 bits, the highest bit first, slave select by software. The driver sets
 * the clock rate later.
 */
void mx_init(void)
{
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_NVIC_SetPriority(DMA1_Channel4_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);
	HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);

	hspi2.Instance = SPI2;
	hspi2.Init = (SPI_InitTypeDef){ .Mode = SPI_MODE_MASTER, .Direction = SPI_DIRECTION_2LINES,
					.DataSize = SPI_DATASIZE_8BIT, .CLKPolarity = SPI_POLARITY_LOW,
					.CLKPhase = SPI_PHASE_1EDGE, .NSS = SPI_NSS_SOFT,
					.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256,
					.FirstBit = SPI_FIRSTBIT_MSB, .TIMode = SPI_TIMODE_DISABLE,
					.CRCCalculation = SPI_CRCCALCULATION_DISABLE, .CRCPolynomial = 7,
					.CRCLength = SPI_CRC_LENGTH_DATASIZE, .NSSPMode = SPI_NSS_PULSE_DISABLE };
	(void)HAL_SPI_Init(&hspi2);
}
