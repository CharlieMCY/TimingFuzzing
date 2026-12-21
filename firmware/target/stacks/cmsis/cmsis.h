/* Shared by the CMSIS-Driver adapters: they use the CMSIS-Driver interface
 * only. Pins, DMA and interrupts belong to the code that the drivers of the
 * pack CMSIS-Driver_STM32 expect from STM32CubeMX: cfg/<driver>/mx.c.
 */
#ifndef CMSIS_ADAPTER_H
#define CMSIS_ADAPTER_H

#include "Driver_Common.h"

#include "adapter.h"

#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

#endif
