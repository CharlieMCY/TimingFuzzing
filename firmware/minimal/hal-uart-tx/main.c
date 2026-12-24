/* HAL_UART_AbortTransmit_IT() at the moment at which the DMA moves its last byte.
 *
 * Each run sends three bytes with HAL_UART_Transmit_DMA() and aborts after a delay.
 * Right is one callback of each kind at most, and no Tx complete callback after the
 * abort complete callback.
 */
#include "hal.h"

static UART_HandleTypeDef uart;
static DMA_HandleTypeDef dma;
static uint8_t data[3] = { 'a', 'b', 'c' };

void USART3_IRQHandler(void)
{
	HAL_UART_IRQHandler(&uart);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h)
{
	note("Tx complete callback");
}

void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h)
{
	note("abort complete callback");
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
	note("error callback");
}

static void init(void) /* USART3, TX on PB10, through DMA1 channel 2 */
{
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_USART3_FORCE_RESET();
	__HAL_RCC_USART3_RELEASE_RESET();
	pin(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_AF7_USART3);
	dma_channel(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH);
	memset(&uart, 0, sizeof(uart));
	uart.Instance = USART3;
	uart.Init = (UART_InitTypeDef){ .BaudRate = 921600, .WordLength = UART_WORDLENGTH_8B,
					.StopBits = UART_STOPBITS_1, .Parity = UART_PARITY_NONE,
					.Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
					.OverSampling = UART_OVERSAMPLING_16 };
	__HAL_LINKDMA(&uart, hdmatx, dma);
	HAL_UART_Init(&uart);
	irq(USART3_IRQn);
	irq(DMA1_Channel2_IRQn);
}

int main(void)
{
	board_init();
	put("HAL_UART_Transmit_DMA(3 bytes), then HAL_UART_AbortTransmit_IT() after a delay "
	    "in CPU cycles (80 MHz)\n");
	for (uint32_t delay = 0; delay <= 3200; delay += 4) {
		init();
		run_begin();
		HAL_UART_Transmit_DMA(&uart, data, sizeof(data));
		wait_cycles(cycles(), delay);
		if (HAL_UART_AbortTransmit_IT(&uart) != HAL_OK) {
			note("the abort returns an error");
		}
		HAL_Delay(2);
		run_end(delay);
	}
	sweep_done();
	while (1) {
	}
}
