/* The chip as the board of this repository configures it, with USART1 for the serial
 * driver.
 */
#ifndef MINIMAL_MCUCONF_H
#define MINIMAL_MCUCONF_H

#include "../../../target/stacks/chibios/cfg/mcuconf.h"

#undef STM32_SERIAL_USE_USART1
#define STM32_SERIAL_USE_USART1 TRUE

#endif
