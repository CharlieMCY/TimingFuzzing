/******************************************************************************
 * File Name   : MX_Device.h
 * Description : STM32Cube MX parameter definitions
 * Note        : STM32CubeMX generates this file from its project. This one is
 *               written by hand for the bench, in the same form: SPI2, full
 *               duplex master without a slave select, clock on PB10 and data
 *               on PB15 of the STM32L496VET6.
 *               mx.c in this folder holds the code that belongs to it.
 ******************************************************************************/

#ifndef MX_DEVICE_H__
#define MX_DEVICE_H__

/* MX_Device.h version */
#define MX_DEVICE_VERSION                       0x01000000


/*------------------------------ SPI2           -----------------------------*/
#define MX_SPI2                                 1

/* User constant of the project: the clock of the peripheral in Hz */
#define MX_SPI2_PERIPH_CLOCK_FREQ               80000000

/* Pins */

/* SPI2_SCK */
#define MX_SPI2_SCK_Pin                         PB10
#define MX_SPI2_SCK_GPIO_Pin                    GPIO_PIN_10
#define MX_SPI2_SCK_GPIOx                       GPIOB
#define MX_SPI2_SCK_GPIO_Mode                   GPIO_MODE_AF_PP
#define MX_SPI2_SCK_GPIO_PuPd                   GPIO_PULLDOWN
#define MX_SPI2_SCK_GPIO_Speed                  GPIO_SPEED_FREQ_HIGH
#define MX_SPI2_SCK_GPIO_AF                     GPIO_AF5_SPI2

/* SPI2_MOSI */
#define MX_SPI2_MOSI_Pin                        PB15
#define MX_SPI2_MOSI_GPIO_Pin                   GPIO_PIN_15
#define MX_SPI2_MOSI_GPIOx                      GPIOB
#define MX_SPI2_MOSI_GPIO_Mode                  GPIO_MODE_AF_PP
#define MX_SPI2_MOSI_GPIO_PuPd                  GPIO_PULLUP
#define MX_SPI2_MOSI_GPIO_Speed                 GPIO_SPEED_FREQ_HIGH
#define MX_SPI2_MOSI_GPIO_AF                    GPIO_AF5_SPI2

#endif  /* MX_DEVICE_H__ */
