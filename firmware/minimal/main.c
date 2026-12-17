/* A program with nothing but a driver: start a DMA transfer, abort it after a gap, abort
 * again when nothing runs any more, start the next transfer. Round n has a gap of
 * GAP_FIRST + n CPU cycles. Only ST's HAL, ST's start-up code and these two files.
 *
 * One letter per callback: T complete, A aborted, E error, O any other. S: the main
 * program did not run for 100 ms. A comma stands for the second abort, | for the next
 * start. host/minimal.py reads the letters and the return values from memory.
 */
#include <string.h>
#include "stm32l4xx_hal.h"

#define ROUNDS 8000u

typedef struct { char letter[8]; uint8_t count, stop, again, next; } Round;
struct { uint32_t gap_first; volatile uint32_t now; Round round[ROUNDS + 1u]; } results;
static volatile uint32_t idle_ms, stuck;

static uint8_t data[64] = "abcdefghijklmnopqrstuvwxyz", received[64];
static DMA_HandleTypeDef dma, dma_rx;

static void note(char letter)
{
  Round *r = &results.round[results.now];
  uint32_t mask = __get_PRIMASK();

  __disable_irq();
  if (r->count < sizeof(r->letter)) r->letter[r->count++] = letter;
  __set_PRIMASK(mask);
}

static void halt(void)
{
  while (1) { }
}

static void pins(GPIO_TypeDef *port, uint32_t pin, uint32_t mode, uint32_t function)
{
  GPIO_InitTypeDef init = { .Pin = pin, .Mode = mode, .Pull = GPIO_PULLUP,
                            .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = function };
  HAL_GPIO_Init(port, &init);
}

static void dma_init(DMA_HandleTypeDef *h, DMA_Channel_TypeDef *channel, uint32_t request, uint32_t direction)
{
  memset(h, 0, sizeof(*h));
  h->Instance = channel;
  h->Init = (DMA_InitTypeDef){ .Request = request, .Direction = direction, .PeriphInc = DMA_PINC_DISABLE,
                               .MemInc = DMA_MINC_ENABLE, .PeriphDataAlignment = DMA_PDATAALIGN_BYTE,
                               .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL,
                               .Priority = DMA_PRIORITY_HIGH };
  HAL_DMA_DeInit(h);
  if (HAL_DMA_Init(h) != HAL_OK) halt();
}

static const IRQn_Type lines[];
static const unsigned line_count;

static void interrupts(int on)
{
  for (unsigned i = 0; i < line_count; i++) {
    if (on) {
      HAL_NVIC_ClearPendingIRQ(lines[i]);
      HAL_NVIC_SetPriority(lines[i], 1, 0);
      HAL_NVIC_EnableIRQ(lines[i]);
    } else {
      HAL_NVIC_DisableIRQ(lines[i]);
    }
  }
}

#include "drivers.h"

static const unsigned line_count = sizeof(lines) / sizeof(lines[0]);

void SysTick_Handler(void)            /* priority 0, the drivers have 1 */
{
  HAL_IncTick();
  if (++idle_ms > 100u && !stuck) {
    stuck = 1;
    note('S');
    interrupts(0);
  }
}

static void restart(void)
{
  interrupts(0);
  idle_ms = 0;
  if (init() != HAL_OK) halt();
  stuck = 0;
  idle_ms = 0;
  interrupts(1);
}

static void pause(void)
{
  HAL_Delay(1);
  idle_ms = 0;
}

static void clock(void)               /* 80 MHz, as in ST's examples */
{
  RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_MSI, .MSIState = RCC_MSI_ON,
                             .MSIClockRange = RCC_MSIRANGE_6,
                             .MSICalibrationValue = RCC_MSICALIBRATION_DEFAULT,
                             .PLL = { .PLLState = RCC_PLL_ON, .PLLSource = RCC_PLLSOURCE_MSI, .PLLM = 1,
                                      .PLLN = 40, .PLLR = 2, .PLLP = 7, .PLLQ = 4 } };
  RCC_ClkInitTypeDef clk = { .ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 |
                                          RCC_CLOCKTYPE_PCLK2,
                             .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK, .AHBCLKDivider = RCC_SYSCLK_DIV1,
                             .APB1CLKDivider = RCC_HCLK_DIV1, .APB2CLKDivider = RCC_HCLK_DIV1 };
  if (HAL_RCC_OscConfig(&osc) != HAL_OK || HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK) halt();
}

void __libc_init_array(void) { }      /* ST's start-up code calls it; C needs nothing from it */

int main(void)
{
  HAL_Init();
  clock();
  HAL_InitTick(0);                    /* so that it runs when another interrupt fires without end */
  __HAL_RCC_DMA1_CLK_ENABLE();
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  results.gap_first = GAP_FIRST;
  restart();

  while (results.now < ROUNDS) {
    Round *r = &results.round[results.now];
    uint32_t begin;

    if (start(LENGTH) != HAL_OK) halt();
    begin = DWT->CYCCNT;
    while (DWT->CYCCNT - begin < GAP_FIRST + results.now) { }
    r->stop = stop();
    pause();
    note(',');
    r->again = stop();
    pause();
    note('|');
    r->next = start(LENGTH);
    pause();
    if (stuck || r->next != HAL_OK || r->letter[r->count - 1u] != 'T') restart();
    results.now++;
  }
  while (1) { }
}
