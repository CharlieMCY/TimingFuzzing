/* HAL_SPI_Abort_IT() of a full-duplex DMA transfer, at every moment of the transfer.
 *
 * Each run starts HAL_SPI_TransmitReceive_DMA() with eight bytes and aborts after a
 * delay. Right is: the abort complete callback comes, the abort returns HAL_OK, no
 * byte stays in the Tx FIFO, and HAL_SPI_GetError() gives no error.
 */
#include "hal.h"

static SPI_HandleTypeDef spi;
static DMA_HandleTypeDef dma_tx, dma_rx;
static uint8_t data[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, received[8];

void SPI2_IRQHandler(void)
{
	HAL_SPI_IRQHandler(&spi);
}

void DMA1_Channel4_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_rx);
}

void DMA1_Channel5_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h)
{
	note("Tx/Rx complete callback");
}

void HAL_SPI_AbortCpltCallback(SPI_HandleTypeDef *h)
{
	note("abort complete callback");
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h)
{
	note("error callback");
}

static void init(void) /* SPI2 as master at 625 kHz, SCK on PB10, MOSI on PB15, DMA1 channels 4 and 5 */
{
	__HAL_RCC_SPI2_CLK_ENABLE();
	__HAL_RCC_SPI2_FORCE_RESET();
	__HAL_RCC_SPI2_RELEASE_RESET();
	pin(GPIOB, GPIO_PIN_10 | GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_AF5_SPI2);
	dma_channel(&dma_tx, DMA1_Channel5, DMA_REQUEST_1, DMA_MEMORY_TO_PERIPH);
	dma_channel(&dma_rx, DMA1_Channel4, DMA_REQUEST_1, DMA_PERIPH_TO_MEMORY);
	memset(&spi, 0, sizeof(spi));
	spi.Instance = SPI2;
	spi.Init = (SPI_InitTypeDef){ .Mode = SPI_MODE_MASTER, .Direction = SPI_DIRECTION_2LINES,
				      .DataSize = SPI_DATASIZE_8BIT, .CLKPolarity = SPI_POLARITY_LOW,
				      .CLKPhase = SPI_PHASE_1EDGE, .NSS = SPI_NSS_SOFT,
				      .BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128,
				      .FirstBit = SPI_FIRSTBIT_MSB, .TIMode = SPI_TIMODE_DISABLE,
				      .CRCCalculation = SPI_CRCCALCULATION_DISABLE, .CRCPolynomial = 7,
				      .NSSPMode = SPI_NSS_PULSE_DISABLE };
	__HAL_LINKDMA(&spi, hdmatx, dma_tx);
	__HAL_LINKDMA(&spi, hdmarx, dma_rx);
	HAL_SPI_Init(&spi);
	irq(SPI2_IRQn);
	irq(DMA1_Channel4_IRQn);
	irq(DMA1_Channel5_IRQn);
}

int main(void)
{
	static const char *const level[] = { NULL, "a quarter of the Tx FIFO is still full",
					     "half of the Tx FIFO is still full",
					     "more than half of the Tx FIFO is still full" };

	board_init();
	put("HAL_SPI_TransmitReceive_DMA(8 bytes, 625 kHz), then HAL_SPI_Abort_IT() after a delay "
	    "in CPU cycles (80 MHz)\n");
	for (uint32_t delay = 0; delay <= 10000; delay += 8) {
		uint32_t left;

		init();
		run_begin();
		HAL_SPI_TransmitReceive_DMA(&spi, data, received, sizeof(data));
		wait_cycles(cycles(), delay);
		if (HAL_SPI_Abort_IT(&spi) != HAL_OK) {
			note("the abort returns HAL_ERROR");
		}
		HAL_Delay(2);
		left = (SPI2->SR & SPI_SR_FTLVL) >> SPI_SR_FTLVL_Pos;
		if (left != 0) {
			note(level[left]);
		}
		if (HAL_SPI_GetError(&spi) != HAL_SPI_ERROR_NONE) {
			note("HAL_SPI_GetError() is not HAL_SPI_ERROR_NONE");
		}
		run_end(delay);
	}
	sweep_done();
	while (1) {
	}
}
