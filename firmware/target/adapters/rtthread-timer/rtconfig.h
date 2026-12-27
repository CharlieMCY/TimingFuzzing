/* rtthread-timer: the timer device of the clock_time subsystem on TIM2,
 * "timer2" (board/board.h). The build compiles the TIM module of the HAL,
 * which drv_tim.c and TIM4 need, only with RT_USING_HWTIMER.
 */
#define RT_USING_CLOCK_TIME
#define RT_USING_HWTIMER
#define BSP_USING_TIM
#define BSP_USING_TIM2
