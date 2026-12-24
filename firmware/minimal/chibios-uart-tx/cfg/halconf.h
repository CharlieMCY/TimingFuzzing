/* The HAL as the board of this repository configures it, with the serial driver for
 * the console of the program. mcuconf.h of this folder comes first: the file of the
 * board includes its own one.
 */
#define HAL_USE_SERIAL TRUE
#include "mcuconf.h"
#include "../../../target/stacks/chibios/cfg/halconf.h"
