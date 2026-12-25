/* The program of the target firmware in a framework that has set the clock
 * before it calls main().
 */
#include "control.h"

int main(void)
{
	control_init();
	core_run();
	return 0;
}
