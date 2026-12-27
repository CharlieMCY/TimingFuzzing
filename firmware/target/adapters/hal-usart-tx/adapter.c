/* The adapter of ST's HAL USART driver: USART3 sends on PB10 (AF7, push-pull, pull-up),
 * 8 data bits, no parity, 1 stop bit, transmitter only, through DMA1 channel 2 (request 2).
 * The interrupts of DMA1 channel 2 and of USART3 have priority 1. HAL_USART_Init() sets the
 * baud rate: 115200 in adapter_init(), the speed of the round in adapter_speed().
 *
 * Call                    Function                                    Number
 * HAL_USART_Transmit_DMA  HAL_USART_Transmit_DMA(&usart, data, size)  its HAL_StatusTypeDef
 * HAL_USART_Abort_IT      HAL_USART_Abort_IT(&usart)                  its HAL_StatusTypeDef
 * HAL_USART_GetState      HAL_USART_GetState(&usart)                  its HAL_USART_StateTypeDef
 *
 * Notification                 Callback of the driver         data, amount
 * HAL_USART_TxCpltCallback     HAL_USART_TxCpltCallback()     NULL, -1
 * HAL_USART_ErrorCallback      HAL_USART_ErrorCallback()      NULL, -1
 * HAL_USART_AbortCpltCallback  HAL_USART_AbortCpltCallback()  NULL, -1
 *
 * No call is left out: the documentation forbids none of them in the main program, with
 * interrupts masked or in a callback.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char tx_cplt[] = "HAL_USART_TxCpltCallback";
static const char error[] = "HAL_USART_ErrorCallback";
static const char abort_cplt[] = "HAL_USART_AbortCpltCallback";

static DMA_HandleTypeDef dma = {
	.Instance = DMA1_Channel2,
	.Init = {
		.Request = DMA_REQUEST_2,
		.Direction = DMA_MEMORY_TO_PERIPH,
		.PeriphInc = DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		.MemDataAlignment = DMA_MDATAALIGN_BYTE,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_LOW,
	},
};

static USART_HandleTypeDef usart = {
	.Instance = USART3,
	.Init = {
		.BaudRate = 115200,
		.WordLength = USART_WORDLENGTH_8B,
		.StopBits = USART_STOPBITS_1,
		.Parity = USART_PARITY_NONE,
		.Mode = USART_MODE_TX,
		.CLKPolarity = USART_POLARITY_LOW,
		.CLKPhase = USART_PHASE_1EDGE,
		.CLKLastBit = USART_LASTBIT_DISABLE,
	},
};

void HAL_USART_MspInit(USART_HandleTypeDef *husart)
{
	GPIO_InitTypeDef tx = {
		.Pin = GPIO_PIN_10,
		.Mode = GPIO_MODE_AF_PP,
		.Pull = GPIO_PULLUP,
		.Speed = GPIO_SPEED_FREQ_VERY_HIGH,
		.Alternate = GPIO_AF7_USART3,
	};

	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	HAL_DMA_Init(&dma);
	__HAL_LINKDMA(husart, hdmatx, dma);
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
}

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma);
}

void USART3_IRQHandler(void)
{
	HAL_USART_IRQHandler(&usart);
}

void HAL_USART_TxCpltCallback(USART_HandleTypeDef *husart)
{
	core_note(tx_cplt, NULL, -1);
}

void HAL_USART_ErrorCallback(USART_HandleTypeDef *husart)
{
	core_note(error, NULL, -1);
}

void HAL_USART_AbortCpltCallback(USART_HandleTypeDef *husart)
{
	core_note(abort_cplt, NULL, -1);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_USART_Transmit_DMA(&usart, data, (uint16_t)size);
}

static int32_t abort_it(uint8_t *data, uint32_t size)
{
	return HAL_USART_Abort_IT(&usart);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_USART_GetState(&usart);
}

const adapter_call adapter_calls[] = { transmit_dma, abort_it, get_state };
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	return HAL_USART_Init(&usart) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	usart.Init.BaudRate = hz;
	return HAL_USART_Init(&usart) == HAL_OK ? 0 : -1;
}
