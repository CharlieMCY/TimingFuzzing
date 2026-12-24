/* HAL_USART_Abort_IT() at the moment at which the DMA moves its last byte.
 *
 * Each run sends three bytes with HAL_USART_Transmit_DMA() and aborts after a delay.
 * Right is one callback of each kind at most, no completion callback after the abort
 * complete callback, and never a Tx/Rx complete callback: nothing is received.
 */
#include "hal.h"

static USART_HandleTypeDef usart;
static DMA_HandleTypeDef dma;
static uint8_t data[3] = { 'a', 'b', 'c' };

void USART3_IRQHandler(void)
{
	HAL_USART_IRQHandler(&usart);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

void HAL_USART_TxCpltCallback(USART_HandleTypeDef *h)
{
	note("Tx complete callback");
}

void HAL_USART_TxRxCpltCallback(USART_HandleTypeDef *h)
{
	note("Tx/Rx complete callback");
}

void HAL_USART_RxCpltCallback(USART_HandleTypeDef *h)
{
	note("Rx complete callback");
}

void HAL_USART_AbortCpltCallback(USART_HandleTypeDef *h)
{
	note("abort complete callback");
}

void HAL_USART_ErrorCallback(USART_HandleTypeDef *h)
{
	note("error callback");
}

static void init(void) /* USART3, TX on PB10, through DMA1 channel 2; the clock has no pin */
{
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_USART3_FORCE_RESET();
	__HAL_RCC_USART3_RELEASE_RESET();
	pin(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_AF7_USART3);
	dma_channel(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH);
	memset(&usart, 0, sizeof(usart));
	usart.Instance = USART3;
	usart.Init = (USART_InitTypeDef){ .BaudRate = 921600, .WordLength = USART_WORDLENGTH_8B,
					  .StopBits = USART_STOPBITS_1, .Parity = USART_PARITY_NONE,
					  .Mode = USART_MODE_TX, .CLKPolarity = USART_POLARITY_LOW,
					  .CLKPhase = USART_PHASE_1EDGE,
					  .CLKLastBit = USART_LASTBIT_DISABLE };
	__HAL_LINKDMA(&usart, hdmatx, dma);
	HAL_USART_Init(&usart);
	irq(USART3_IRQn);
	irq(DMA1_Channel2_IRQn);
}

int main(void)
{
	board_init();
	put("HAL_USART_Transmit_DMA(3 bytes), then HAL_USART_Abort_IT() after a delay "
	    "in CPU cycles (80 MHz)\n");
	for (uint32_t delay = 0; delay <= 3200; delay += 4) {
		init();
		run_begin();
		HAL_USART_Transmit_DMA(&usart, data, sizeof(data));
		wait_cycles(cycles(), delay);
		if (HAL_USART_Abort_IT(&usart) != HAL_OK) {
			note("the abort returns an error");
		}
		HAL_Delay(2);
		run_end(delay);
	}
	sweep_done();
	while (1) {
	}
}
