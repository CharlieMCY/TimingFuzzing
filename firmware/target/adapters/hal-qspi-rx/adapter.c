/* STM32Cube HAL QSPI, indirect read by DMA: 0 HAL_QSPI_Command and
 * HAL_QSPI_Receive_DMA, 1 HAL_QSPI_Abort_IT. Reads the on-board flash on PE10 to
 * PE15, one data line; DMA1 channel 5 request 5. The callbacks name no request
 * and no amount.
 */
#include "../hal.h"

static QSPI_HandleTypeDef qspi;
static DMA_HandleTypeDef dma;

static int32_t rx(uint8_t *data, uint32_t size)
{
	QSPI_CommandTypeDef read = { .Instruction = 0x03, .InstructionMode = QSPI_INSTRUCTION_1_LINE,
				     .AddressMode = QSPI_ADDRESS_1_LINE, .AddressSize = QSPI_ADDRESS_24_BITS,
				     .DataMode = QSPI_DATA_1_LINE, .NbData = size };
	HAL_StatusTypeDef status = HAL_QSPI_Command(&qspi, &read, 10);

	return status != HAL_OK ? status : HAL_QSPI_Receive_DMA(&qspi, data);
}

static int32_t rx_abort(uint8_t *data, uint32_t size)
{
	return HAL_QSPI_Abort_IT(&qspi);
}

const adapter_call adapter_calls[] = { rx, rx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_QSPI_RxCpltCallback, QSPI_HandleTypeDef)
HAL_NOTE('A', HAL_QSPI_AbortCpltCallback, QSPI_HandleTypeDef)
HAL_NOTE('E', HAL_QSPI_ErrorCallback, QSPI_HandleTypeDef)
HAL_NOTE('O', HAL_QSPI_TxCpltCallback, QSPI_HandleTypeDef)
HAL_NOTE('O', HAL_QSPI_CmdCpltCallback, QSPI_HandleTypeDef)
HAL_NOTE('O', HAL_QSPI_StatusMatchCallback, QSPI_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_QSPI_CLK_ENABLE();
	hal_pins(GPIOE, GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15,
		 GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_AF10_QUADSPI);
	if (hal_dma(&dma, DMA1_Channel5, DMA_REQUEST_5, DMA_PERIPH_TO_MEMORY, 1) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&qspi, hdma, dma);
	HAL_IRQ(QUADSPI_IRQn, HAL_QSPI_IRQHandler, &qspi);
	HAL_IRQ(DMA1_Channel5_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	qspi.Instance = QUADSPI;
	qspi.Init = (QSPI_InitTypeDef){ .ClockPrescaler = HAL_RCC_GetHCLKFreq() / hz - 1u, .FifoThreshold = 1,
					.SampleShifting = QSPI_SAMPLE_SHIFTING_HALFCYCLE, .FlashSize = 23,
					.ChipSelectHighTime = QSPI_CS_HIGH_TIME_2_CYCLE,
					.ClockMode = QSPI_CLOCK_MODE_0 };
	return HAL_QSPI_Init(&qspi) == HAL_OK ? 0 : -1;
}
