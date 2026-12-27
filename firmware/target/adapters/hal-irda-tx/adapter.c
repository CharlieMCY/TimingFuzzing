/* Adapter of the IRDA driver of ST's HAL, sending by DMA. USART3 runs in IrDA
 * mode with its transmitter only: 8 data bits, no parity, 1 stop bit, normal
 * power mode, prescaler 1. Its transmit line PB10 has alternate function 7,
 * push-pull, with a pull-down. DMA1 channel 2, request 2, feeds the
 * transmitter. The interrupts of the DMA channel and of USART3 have priority
 * 1. adapter_init() starts the driver at 115200 baud.
 *
 * Calls, each on the handle of USART3:
 * - HAL_IRDA_Transmit_DMA: HAL_IRDA_Transmit_DMA() with the buffer and the
 *   size, a byte for each data unit; its HAL status is the number (HAL_OK 0,
 *   HAL_ERROR 1, HAL_BUSY 2, HAL_TIMEOUT 3).
 * - HAL_IRDA_AbortTransmit_IT: HAL_IRDA_AbortTransmit_IT(); its HAL status is
 *   the number.
 * - HAL_IRDA_GetState: HAL_IRDA_GetState(); the state that it returns is the
 *   number (HAL_IRDA_STATE_READY 0x20, HAL_IRDA_STATE_BUSY_TX 0x21, ...).
 *
 * Notifications: each name stands for the callback of that name,
 * HAL_IRDA_TxCpltCallback(), HAL_IRDA_ErrorCallback() and
 * HAL_IRDA_AbortTransmitCpltCallback(). These get only the handle, so
 * core_note() gets no buffer and the amount -1.
 *
 * Calls not made: none; the documentation forbids none of the calls at any
 * moment or in any place.
 */
#include "stm32l4xx_hal.h"

#include "adapter.h"

static const char note_tx_cplt[] = "HAL_IRDA_TxCpltCallback";
static const char note_error[] = "HAL_IRDA_ErrorCallback";
static const char note_abort_transmit_cplt[] = "HAL_IRDA_AbortTransmitCpltCallback";

static DMA_HandleTypeDef dma_tx = {
	.Instance = DMA1_Channel2,
	.Init = { .Request = DMA_REQUEST_2, .Direction = DMA_MEMORY_TO_PERIPH,
		  .PeriphInc = DMA_PINC_DISABLE, .MemInc = DMA_MINC_ENABLE,
		  .PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
		  .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL,
		  .Priority = DMA_PRIORITY_LOW },
};

static IRDA_HandleTypeDef irda = {
	.Instance = USART3,
	.Init = { .BaudRate = 115200, .WordLength = IRDA_WORDLENGTH_8B,
		  .Parity = IRDA_PARITY_NONE, .Mode = IRDA_MODE_TX, .Prescaler = 1,
		  .PowerMode = IRDA_POWERMODE_NORMAL },
};

void DMA1_Channel2_IRQHandler(void)
{
	HAL_DMA_IRQHandler(&dma_tx);
}

void USART3_IRQHandler(void)
{
	HAL_IRDA_IRQHandler(&irda);
}

void HAL_IRDA_TxCpltCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(note_tx_cplt, NULL, -1);
}

void HAL_IRDA_ErrorCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(note_error, NULL, -1);
}

void HAL_IRDA_AbortTransmitCpltCallback(IRDA_HandleTypeDef *hirda)
{
	core_note(note_abort_transmit_cplt, NULL, -1);
}

static int32_t transmit_dma(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_Transmit_DMA(&irda, data, size);
}

static int32_t abort_transmit_it(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_AbortTransmit_IT(&irda);
}

static int32_t get_state(uint8_t *data, uint32_t size)
{
	return HAL_IRDA_GetState(&irda);
}

const adapter_call adapter_calls[] = {
	transmit_dma,
	abort_transmit_it,
	get_state,
};
const unsigned adapter_call_count = sizeof(adapter_calls) / sizeof(adapter_calls[0]);

void adapter_round(void)
{
}

int adapter_init(void)
{
	GPIO_InitTypeDef tx = { .Pin = GPIO_PIN_10, .Mode = GPIO_MODE_AF_PP,
				.Pull = GPIO_PULLDOWN, .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
				.Alternate = GPIO_AF7_USART3 };

	__HAL_RCC_USART3_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	HAL_GPIO_Init(GPIOB, &tx);
	if (HAL_DMA_Init(&dma_tx) != HAL_OK)
		return -1;
	__HAL_LINKDMA(&irda, hdmatx, dma_tx);
	HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
	HAL_NVIC_SetPriority(USART3_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(USART3_IRQn);
	return HAL_IRDA_Init(&irda) == HAL_OK ? 0 : -1;
}

int adapter_speed(uint32_t hz)
{
	irda.Init.BaudRate = hz;
	return HAL_IRDA_Init(&irda) == HAL_OK ? 0 : -1;
}
