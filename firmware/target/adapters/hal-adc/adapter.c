/* STM32Cube HAL ADC, one sequence by DMA: 0 HAL_ADC_Start_DMA, 1 HAL_ADC_Stop_DMA.
 * ADC1 converts the internal reference four times; DMA1 channel 1 request 0. The size
 * of a request counts sequences and is always 1. The callbacks name no request and
 * no amount.
 */
#include "../hal.h"

static ADC_HandleTypeDef adc;
static DMA_HandleTypeDef dma;
static const uint32_t rank[] = { ADC_REGULAR_RANK_1, ADC_REGULAR_RANK_2, ADC_REGULAR_RANK_3, ADC_REGULAR_RANK_4 };

static int32_t start(uint8_t *data, uint32_t size)
{
	return HAL_ADC_Start_DMA(&adc, (uint32_t *)data, ARRAY_SIZE(rank));
}

static int32_t stop(uint8_t *data, uint32_t size)
{
	return HAL_ADC_Stop_DMA(&adc);
}

const adapter_call adapter_calls[] = { start, stop };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_ADC_ConvCpltCallback, ADC_HandleTypeDef)
HAL_NOTE('E', HAL_ADC_ErrorCallback, ADC_HandleTypeDef)
HAL_NOTE('O', HAL_ADCEx_InjectedConvCpltCallback, ADC_HandleTypeDef)

int adapter_init(void)
{
	__HAL_RCC_ADC_CLK_ENABLE();
	if (hal_dma(&dma, DMA1_Channel1, DMA_REQUEST_0, DMA_PERIPH_TO_MEMORY, 2) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&adc, DMA_Handle, dma);
	adc.Instance = ADC1;
	adc.Init = (ADC_InitTypeDef){ .ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4, .Resolution = ADC_RESOLUTION_12B,
				      .DataAlign = ADC_DATAALIGN_RIGHT, .ScanConvMode = ADC_SCAN_ENABLE,
				      .EOCSelection = ADC_EOC_SEQ_CONV, .NbrOfConversion = ARRAY_SIZE(rank),
				      .NbrOfDiscConversion = 1, .ExternalTrigConv = ADC_SOFTWARE_START,
				      .ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE,
				      .Overrun = ADC_OVR_DATA_PRESERVED };
	if (HAL_ADC_Init(&adc) != HAL_OK) {
		return -1;
	}
	for (unsigned i = 0; i < ARRAY_SIZE(rank); i++) {
		ADC_ChannelConfTypeDef channel = { .Channel = ADC_CHANNEL_VREFINT, .Rank = rank[i],
						   .SamplingTime = ADC_SAMPLETIME_247CYCLES_5,
						   .SingleDiff = ADC_SINGLE_ENDED,
						   .OffsetNumber = ADC_OFFSET_NONE };

		if (HAL_ADC_ConfigChannel(&adc, &channel) != HAL_OK) {
			return -1;
		}
	}
	HAL_IRQ(ADC1_2_IRQn, HAL_ADC_IRQHandler, &adc);
	HAL_IRQ(DMA1_Channel1_IRQn, HAL_DMA_IRQHandler, &dma);
	return 0;
}

int adapter_speed(uint32_t hz)
{
	return HAL_RCC_GetHCLKFreq() / 4u == hz ? 0 : -1;
}
