/* Board file of ChibiOS for the Alientek Pandora with an STM32L496VET6: no
 * crystal is used, and every pin stays as it is after a reset. An adapter sets
 * the pins of its driver; the bench core sets its own.
 */
#ifndef BOARD_H
#define BOARD_H

#define BOARD_NAME                  "Alientek Pandora STM32L496"

#define STM32_LSECLK                0U
#define STM32_LSEDRV                (3U << 3U)
#define STM32_HSECLK                0U
#define STM32_VDD                   330U

#ifndef STM32L496xx /* the build names the chip for the bench core too */
#define STM32L496xx
#endif

/* The reset values of the reference manual: all pins analog, but the debug port. */
#define VAL_GPIOA_MODER             0xABFFFFFFU
#define VAL_GPIOA_OSPEEDR           0x0C000000U
#define VAL_GPIOA_PUPDR             0x64000000U
#define VAL_GPIOB_MODER             0xFFFFFEBFU
#define VAL_GPIOB_OSPEEDR           0x000000C0U
#define VAL_GPIOB_PUPDR             0x00000100U
#define VAL_GPIOC_MODER             0xFFFFFFFFU
#define VAL_GPIOC_OSPEEDR           0U
#define VAL_GPIOC_PUPDR             0U
#define VAL_GPIOD_MODER             0xFFFFFFFFU
#define VAL_GPIOD_OSPEEDR           0U
#define VAL_GPIOD_PUPDR             0U
#define VAL_GPIOE_MODER             0xFFFFFFFFU
#define VAL_GPIOE_OSPEEDR           0U
#define VAL_GPIOE_PUPDR             0U
#define VAL_GPIOF_MODER             0xFFFFFFFFU
#define VAL_GPIOF_OSPEEDR           0U
#define VAL_GPIOF_PUPDR             0U
#define VAL_GPIOG_MODER             0xFFFFFFFFU
#define VAL_GPIOG_OSPEEDR           0U
#define VAL_GPIOG_PUPDR             0U
#define VAL_GPIOH_MODER             0xFFFFFFFFU
#define VAL_GPIOH_OSPEEDR           0U
#define VAL_GPIOH_PUPDR             0U
#define VAL_GPIOI_MODER             0xFFFFFFFFU
#define VAL_GPIOI_OSPEEDR           0U
#define VAL_GPIOI_PUPDR             0U

#define VAL_GPIOA_OTYPER 0U
#define VAL_GPIOA_ODR 0U
#define VAL_GPIOA_AFRL 0U
#define VAL_GPIOA_AFRH 0U
#define VAL_GPIOA_ASCR 0U
#define VAL_GPIOA_LOCKR 0U
#define VAL_GPIOB_OTYPER 0U
#define VAL_GPIOB_ODR 0U
#define VAL_GPIOB_AFRL 0U
#define VAL_GPIOB_AFRH 0U
#define VAL_GPIOB_ASCR 0U
#define VAL_GPIOB_LOCKR 0U
#define VAL_GPIOC_OTYPER 0U
#define VAL_GPIOC_ODR 0U
#define VAL_GPIOC_AFRL 0U
#define VAL_GPIOC_AFRH 0U
#define VAL_GPIOC_ASCR 0U
#define VAL_GPIOC_LOCKR 0U
#define VAL_GPIOD_OTYPER 0U
#define VAL_GPIOD_ODR 0U
#define VAL_GPIOD_AFRL 0U
#define VAL_GPIOD_AFRH 0U
#define VAL_GPIOD_ASCR 0U
#define VAL_GPIOD_LOCKR 0U
#define VAL_GPIOE_OTYPER 0U
#define VAL_GPIOE_ODR 0U
#define VAL_GPIOE_AFRL 0U
#define VAL_GPIOE_AFRH 0U
#define VAL_GPIOE_ASCR 0U
#define VAL_GPIOE_LOCKR 0U
#define VAL_GPIOF_OTYPER 0U
#define VAL_GPIOF_ODR 0U
#define VAL_GPIOF_AFRL 0U
#define VAL_GPIOF_AFRH 0U
#define VAL_GPIOF_ASCR 0U
#define VAL_GPIOF_LOCKR 0U
#define VAL_GPIOG_OTYPER 0U
#define VAL_GPIOG_ODR 0U
#define VAL_GPIOG_AFRL 0U
#define VAL_GPIOG_AFRH 0U
#define VAL_GPIOG_ASCR 0U
#define VAL_GPIOG_LOCKR 0U
#define VAL_GPIOH_OTYPER 0U
#define VAL_GPIOH_ODR 0U
#define VAL_GPIOH_AFRL 0U
#define VAL_GPIOH_AFRH 0U
#define VAL_GPIOH_ASCR 0U
#define VAL_GPIOH_LOCKR 0U
#define VAL_GPIOI_OTYPER 0U
#define VAL_GPIOI_ODR 0U
#define VAL_GPIOI_AFRL 0U
#define VAL_GPIOI_AFRH 0U
#define VAL_GPIOI_ASCR 0U
#define VAL_GPIOI_LOCKR 0U

#if !defined(_FROM_ASM_)
#ifdef __cplusplus
extern "C" {
#endif
  void boardInit(void);
#ifdef __cplusplus
}
#endif
#endif /* _FROM_ASM_ */

#endif /* BOARD_H */
