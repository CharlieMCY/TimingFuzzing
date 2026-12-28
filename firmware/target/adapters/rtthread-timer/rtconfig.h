/* Options of the adapter: TIM2 as a timer device of clock_time */
#define RT_USING_CLOCK_TIME
/* the HAL package compiles its TIM sources with RT_USING_HWTIMER, not with RT_USING_CLOCK_TIME */
#define RT_USING_HWTIMER
#define BSP_USING_TIM
#define BSP_USING_TIM2
