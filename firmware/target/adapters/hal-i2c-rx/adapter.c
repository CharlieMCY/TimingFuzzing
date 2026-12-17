/* STM32Cube HAL I2C, controller, receive by DMA: 0 HAL_I2C_Master_Receive_DMA,
 * 1 HAL_I2C_Master_Abort_IT. I2C3 on PC0 and PC1, DMA1 channel 3 request 3; reads
 * from the first on-board sensor that answers. The callbacks name no request
 * and no amount.
 */
#include "../hal.h"

#define SCL GPIO_PIN_0
#define SDA GPIO_PIN_1

static I2C_HandleTypeDef i2c;
static DMA_HandleTypeDef dma;
static uint16_t address;

static int32_t rx(uint8_t *data, uint32_t size)
{
	return HAL_I2C_Master_Receive_DMA(&i2c, address, data, size);
}

static int32_t rx_abort(uint8_t *data, uint32_t size)
{
	return HAL_I2C_Master_Abort_IT(&i2c, address);
}

const adapter_call adapter_calls[] = { rx, rx_abort };
const unsigned adapter_call_count = ARRAY_SIZE(adapter_calls);

HAL_NOTE('C', HAL_I2C_MasterRxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('A', HAL_I2C_AbortCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('E', HAL_I2C_ErrorCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_MasterTxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_MemTxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_MemRxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_SlaveTxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_SlaveRxCpltCallback, I2C_HandleTypeDef)
HAL_NOTE('O', HAL_I2C_ListenCpltCallback, I2C_HandleTypeDef)

/* Nine clocks and a stop: a sensor that was cut in the middle of a byte lets the bus go. */
static void free_bus(void)
{
	__HAL_RCC_GPIOC_CLK_ENABLE();
	HAL_GPIO_WritePin(GPIOC, SCL | SDA, GPIO_PIN_SET);
	hal_pins(GPIOC, SCL | SDA, GPIO_MODE_OUTPUT_OD, GPIO_PULLUP, 0);
	for (unsigned i = 0; i < 9u; i++) {
		HAL_GPIO_WritePin(GPIOC, SCL, GPIO_PIN_RESET);
		HAL_Delay(1);
		HAL_GPIO_WritePin(GPIOC, SCL, GPIO_PIN_SET);
		HAL_Delay(1);
	}
	HAL_GPIO_WritePin(GPIOC, SDA, GPIO_PIN_RESET);
	HAL_Delay(1);
	HAL_GPIO_WritePin(GPIOC, SDA, GPIO_PIN_SET);
	HAL_Delay(1);
}

int adapter_init(void)
{
	static const uint8_t sensors[] = { 0x68, 0x1e, 0x38, 0x10 };

	__HAL_RCC_I2C3_CLK_ENABLE();
	free_bus();
	hal_pins(GPIOC, SCL | SDA, GPIO_MODE_AF_OD, GPIO_PULLUP, GPIO_AF4_I2C3);
	if (hal_dma(&dma, DMA1_Channel3, DMA_REQUEST_3, DMA_PERIPH_TO_MEMORY, 1) != 0 ||
	    adapter_speed(100000) != 0) {
		return -1;
	}
	__HAL_LINKDMA(&i2c, hdmarx, dma);
	HAL_IRQ(I2C3_EV_IRQn, HAL_I2C_EV_IRQHandler, &i2c);
	HAL_IRQ(I2C3_ER_IRQn, HAL_I2C_ER_IRQHandler, &i2c);
	HAL_IRQ(DMA1_Channel3_IRQn, HAL_DMA_IRQHandler, &dma);
	for (unsigned i = 0; i < ARRAY_SIZE(sensors); i++) {
		address = sensors[i] << 1;
		if (HAL_I2C_IsDeviceReady(&i2c, address, 2, 5) == HAL_OK) {
			return 0;
		}
	}
	return -1;
}

int adapter_speed(uint32_t hz)
{
	i2c.Instance = I2C3;
	i2c.Init = (I2C_InitTypeDef){ .Timing = hz == 100000 ? 0x10909CEC : 0x00702991, /* PCLK1 80 MHz */
				      .AddressingMode = I2C_ADDRESSINGMODE_7BIT,
				      .DualAddressMode = I2C_DUALADDRESS_DISABLE,
				      .GeneralCallMode = I2C_GENERALCALL_DISABLE,
				      .NoStretchMode = I2C_NOSTRETCH_DISABLE };
	return HAL_I2C_Init(&i2c) == HAL_OK ? 0 : -1;
}
