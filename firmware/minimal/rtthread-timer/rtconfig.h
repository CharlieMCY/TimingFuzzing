/* Options of the minimal program rtthread-timer: the timer device on TIM2, and the
 * console on USART1 of the board. RT_USING_HWTIMER makes the package of ST's HAL
 * compile its timer file.
 */
#define RT_USING_CLOCK_TIME
#define RT_USING_HWTIMER
#define BSP_USING_TIM
#define BSP_USING_TIM2
#define BSP_USING_UART1
#define RT_USING_CONSOLE
#define RT_CONSOLEBUF_SIZE 256
#define RT_CONSOLE_DEVICE_NAME "uart1"
