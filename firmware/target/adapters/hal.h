/* Shared by the STM32Cube HAL adapters: they use the HAL only, and Zephyr for
 * nothing but the interrupt table.
 */
#ifndef HAL_ADAPTER_H
#define HAL_ADAPTER_H

#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <stm32l4xx_hal.h>

#include "adapter.h"

/* Defines a callback that notes an end. An adapter notes every end callback of its
 * driver: C, A and E are the ends of its own requests, O is any other.
 */
#define HAL_NOTE(kind, callback, handle)                                                           \
	void callback(handle *h)                                                                   \
	{                                                                                          \
		bench_note(kind, NULL, -1);                                                        \
	}

/* Connects an interrupt line to the HAL handler of a handle. */
#define HAL_IRQ(line, handler, handle)                                                             \
	do {                                                                                       \
		IRQ_CONNECT(line, 0, handler, handle, 0);                                          \
		irq_enable(line);                                                                  \
	} while (0)

/* A DMA channel for items of `bytes` bytes: 1, 2 or 4. */
static inline int hal_dma(DMA_HandleTypeDef *dma, DMA_Channel_TypeDef *channel, uint32_t request,
			  uint32_t direction, uint32_t bytes)
{
	__HAL_RCC_DMA1_CLK_ENABLE();
	__HAL_RCC_DMA2_CLK_ENABLE();
	dma->Instance = channel;
	dma->Init = (DMA_InitTypeDef){
		.Request = request,
		.Direction = direction,
		.PeriphInc = direction == DMA_MEMORY_TO_MEMORY ? DMA_PINC_ENABLE : DMA_PINC_DISABLE,
		.MemInc = DMA_MINC_ENABLE,
		.PeriphDataAlignment = bytes / 2u * DMA_PDATAALIGN_HALFWORD,
		.MemDataAlignment = bytes / 2u * DMA_MDATAALIGN_HALFWORD,
		.Mode = DMA_NORMAL,
		.Priority = DMA_PRIORITY_HIGH,
	};
	return HAL_DMA_Init(dma) == HAL_OK ? 0 : -1;
}

/* Pins with an alternate function. */
static inline void hal_pins(GPIO_TypeDef *port, uint32_t pins, uint32_t mode, uint32_t pull, uint32_t function)
{
	GPIO_InitTypeDef init = { .Pin = pins, .Mode = mode, .Pull = pull,
				  .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = function };

	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_GPIOC_CLK_ENABLE();
	__HAL_RCC_GPIOE_CLK_ENABLE();
	HAL_GPIO_Init(port, &init);
}

#endif
