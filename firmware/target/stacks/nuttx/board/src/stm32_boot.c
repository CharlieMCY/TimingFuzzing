/* Board code of NuttX for the Alientek Pandora, the part that is the same for
 * every driver: it sets no pin. The part of the driver under test is the file
 * board.c of its adapter.
 */
#include <nuttx/config.h>

#include "stm32l4_start.h"

/* NuttX calls this early, before it initializes any device. */
void stm32_board_initialize(void)
{
}
