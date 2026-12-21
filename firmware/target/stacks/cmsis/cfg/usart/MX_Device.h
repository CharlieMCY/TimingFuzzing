/******************************************************************************
 * File Name   : MX_Device.h
 * Description : STM32Cube MX parameter definitions
 * Note        : STM32CubeMX generates this file from its project. This one is
 *               written by hand for the bench, in the same form: USART3,
 *               asynchronous, transmit only, on PB10 of the STM32L496VET6.
 *               mx.c in this folder holds the code that belongs to it.
 ******************************************************************************/

#ifndef MX_DEVICE_H__
#define MX_DEVICE_H__

/* MX_Device.h version */
#define MX_DEVICE_VERSION                       0x01000000


/*------------------------------ USART3         -----------------------------*/
#define MX_USART3                               1

/* Virtual mode */
#define MX_USART3_VM                            VM_ASYNC
#define MX_USART3_VM_ASYNC                      1

/* Pins */

/* USART3_TX */
#define MX_USART3_TX_Pin                        PB10
#define MX_USART3_TX_GPIO_Pin                   GPIO_PIN_10
#define MX_USART3_TX_GPIOx                      GPIOB
#define MX_USART3_TX_GPIO_Mode                  GPIO_MODE_AF_PP
#define MX_USART3_TX_GPIO_PuPd                  GPIO_PULLUP
#define MX_USART3_TX_GPIO_Speed                 GPIO_SPEED_FREQ_HIGH
#define MX_USART3_TX_GPIO_AF                    GPIO_AF7_USART3

#endif  /* MX_DEVICE_H__ */
