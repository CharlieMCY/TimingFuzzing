/* The code that the USART driver of the pack CMSIS-Driver_STM32 expects from
 * STM32CubeMX, written by hand for the bench (MX_Device.h in this folder): the
 * handle huart3, its first set-up, the pin, the DMA channel and the interrupts.
 * USART3 transmits on PB10 through DMA1 channel 2, request 2. PB11 is not
 * connected: the receiver stays off and its pin is not set up.
 *
 * PB10 has a pull-up, also while the HAL has switched USART3 off: the line
 * rests high whenever the transmitter lets it go.
 */
#include "stm32l4xx_hal.h"

UART_HandleTypeDef huart3;
static DMA_HandleTypeDef hdma_usart3_tx;

static void pin(uint32_t mode)
{
	GPIO_InitTypeDef init = { .Pin = GPIO_PIN_10, .Mode = mode, .Pull = GPIO_PULLUP,
				  .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF7_USART3 };

	__HAL_RCC_GPIOB_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &init);
}

/* The HAL calls it from HAL_UART_Init when the handle is new or was switched off. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
	RCC_PeriphCLKInitTypeDef clock = { .PeriphClockSelection = RCC_PERIPHCLK_USART3,
					   .Usart3ClockSelection = RCC_USART3CLKSOURCE_PCLK1 };

	if (huart->Instance != USART3) {
		return;
	}
	(void)HAL_RCCEx_PeriphCLKConfig(&clock);
	__HAL_RCC_USART3_CLK_ENABLE();
	pin(GPIO_MODE_AF_PP);

	hdma_usart3_tx.Instance = DMA1_Channel2;
	hdma_usart3_tx.Init = (DMA_InitTypeDef){ .Request = DMA_REQUEST_2, .Direction = DMA_MEMORY_TO_PERIPH,
						 .PeriphInc = DMA_PINC_DISABLE, .MemInc = DMA_MINC_ENABLE,
						 .PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
						 .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL,
						 .Priority = DMA_PRIORITY_LOW };
	(void)HAL_DMA_Init(&hdma_usart3_tx);
	__HAL_LINKDMA(huart, hdmatx, hdma_usart3_tx);

	HAL_NVIC_SetPriority(USART3_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
}

/* The HAL calls it from HAL_UART_DeInit. */
void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
	if (huart->Instance != USART3) {
		return;
	}
	__HAL_RCC_USART3_CLK_DISABLE();
	pin(GPIO_MODE_INPUT);
	(void)HAL_DMA_DeInit(huart->hdmatx);
	HAL_NVIC_DisableIRQ(USART3_IRQn);
}

void USART3_IRQHandler(void)
{
	HAL_UART_IRQHandler(&huart3);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&hdma_usart3_tx);
}

/* MX_DMA_Init and MX_USART3_UART_Init of a generated program: 8N1, transmit
 * only. The driver sets the baud rate later.
 */
void mx_init(void)
{
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);

	huart3.Instance = USART3;
	huart3.Init = (UART_InitTypeDef){ .BaudRate = 115200, .WordLength = UART_WORDLENGTH_8B,
					  .StopBits = UART_STOPBITS_1, .Parity = UART_PARITY_NONE,
					  .Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
					  .OverSampling = UART_OVERSAMPLING_16,
					  .OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE };
	huart3.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
	(void)HAL_UART_Init(&huart3);
}
