/* What the minimal programs of ST's HAL share: clock, console, and the set-up of a pin,
 * a DMA channel and an interrupt line. They use ST's HAL and ST's start-up code and
 * nothing else.
 *
 * The board is an STM32L496 at 80 MHz with its console on USART1 (PA9, 115200 baud).
 */
#include <string.h>
#include "stm32l4xx_hal.h"

static UART_HandleTypeDef console;

static void put(const char *text)
{
	HAL_UART_Transmit(&console, (const uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

#include "sweep.h"

void SysTick_Handler(void)
{
	HAL_IncTick();
}

void __libc_init_array(void) /* ST's start-up code calls it; C needs nothing from it */
{
}

static void pin(GPIO_TypeDef *port, uint32_t pins, uint32_t mode, uint32_t function)
{
	GPIO_InitTypeDef init = { .Pin = pins, .Mode = mode, .Pull = GPIO_PULLUP,
				  .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = function };

	HAL_GPIO_Init(port, &init);
}

static void dma_channel(DMA_HandleTypeDef *dma, DMA_Channel_TypeDef *channel, uint32_t request,
			uint32_t direction)
{
	memset(dma, 0, sizeof(*dma));
	dma->Instance = channel;
	dma->Init = (DMA_InitTypeDef){ .Request = request, .Direction = direction,
				       .PeriphInc = DMA_PINC_DISABLE, .MemInc = DMA_MINC_ENABLE,
				       .PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
				       .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL,
				       .Priority = DMA_PRIORITY_HIGH };
	HAL_DMA_DeInit(dma);
	HAL_DMA_Init(dma);
}

static void irq(IRQn_Type line)
{
	HAL_NVIC_ClearPendingIRQ(line);
	HAL_NVIC_SetPriority(line, 1, 0);
	HAL_NVIC_EnableIRQ(line);
}

static void board_init(void)
{
	RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_MSI, .MSIState = RCC_MSI_ON,
				   .MSIClockRange = RCC_MSIRANGE_6,
				   .MSICalibrationValue = RCC_MSICALIBRATION_DEFAULT,
				   .PLL = { .PLLState = RCC_PLL_ON, .PLLSource = RCC_PLLSOURCE_MSI,
					    .PLLM = 1, .PLLN = 40, .PLLR = 2, .PLLP = 7, .PLLQ = 4 } };
	RCC_ClkInitTypeDef clk = { .ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
						RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
				   .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK,
				   .AHBCLKDivider = RCC_SYSCLK_DIV1, .APB1CLKDivider = RCC_HCLK_DIV1,
				   .APB2CLKDivider = RCC_HCLK_DIV1 };

	HAL_Init();
	HAL_RCC_OscConfig(&osc); /* 80 MHz from the MSI oscillator, as in ST's examples */
	HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
	HAL_InitTick(0); /* the tick also runs inside the callbacks of the drivers */
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_DMA1_CLK_ENABLE();
	__HAL_RCC_USART1_CLK_ENABLE();
	pin(GPIOA, GPIO_PIN_9, GPIO_MODE_AF_PP, GPIO_AF7_USART1);
	console.Instance = USART1;
	console.Init = (UART_InitTypeDef){ .BaudRate = 115200, .WordLength = UART_WORDLENGTH_8B,
					   .StopBits = UART_STOPBITS_1, .Parity = UART_PARITY_NONE,
					   .Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
					   .OverSampling = UART_OVERSAMPLING_16 };
	HAL_UART_Init(&console);
	sweep_init();
}
