/* Edge capture with TIM3 and DMA1: see capture.h. TIM4 runs half a period
 * apart from TIM3 and tells the middle between two overflows.
 */
#include "board.h"
#include "capture.h"

#if defined(STM32F767xx)
#define PRESCALER 5u /* timer clock: 96 MHz, twice APB1 */
#elif defined(STM32H743xx)
#define PRESCALER 3u /* timer clock: HSI 64 MHz, rcc_pclk1 not divided */
#endif

/* Flags of one stream in a status or clear register of DMA1, before the shift. */
#define STREAM_ERRORS 0x0Du /* FIFO, direct mode, transfer */
#define STREAM_FLAGS 0x3Du

/* One input: the timer channel and the DMA stream that serves it. */
struct line {
	DMA_Stream_TypeDef *stream;
	unsigned number;               /* of the stream */
	volatile uint32_t *latch;      /* capture register of the timer channel */
	volatile uint32_t *state;      /* register with the stream's flags */
	volatile uint32_t *clear;      /* register that clears them */
	unsigned shift;                /* of the flags in both */
	uint32_t enable;               /* capture on both edges, in TIM3->CCER */
	uint32_t request;              /* DMA request at a capture, in TIM3->DIER */
	uint32_t lost;                 /* overcapture, in TIM3->SR */
};

static const struct line line[CAPTURE_CHANNELS] = {
	{ DMA1_Stream4, 4, &TIM3->CCR1, &DMA1->HISR, &DMA1->HIFCR, 0,
	  TIM_CCER_CC1E | TIM_CCER_CC1P | TIM_CCER_CC1NP, TIM_DIER_CC1DE, TIM_SR_CC1OF },
	{ DMA1_Stream5, 5, &TIM3->CCR2, &DMA1->HISR, &DMA1->HIFCR, 6,
	  TIM_CCER_CC2E | TIM_CCER_CC2P | TIM_CCER_CC2NP, TIM_DIER_CC2DE, TIM_SR_CC2OF },
	{ DMA1_Stream7, 7, &TIM3->CCR3, &DMA1->HISR, &DMA1->HIFCR, 22,
	  TIM_CCER_CC3E | TIM_CCER_CC3P | TIM_CCER_CC3NP, TIM_DIER_CC3DE, TIM_SR_CC3OF },
	{ DMA1_Stream2, 2, &TIM3->CCR4, &DMA1->LISR, &DMA1->LIFCR, 16,
	  TIM_CCER_CC4E | TIM_CCER_CC4P | TIM_CCER_CC4NP, TIM_DIER_CC4DE, TIM_SR_CC4OF },
};

static uint16_t value[CAPTURE_CHANNELS][CAPTURE_EDGES] __attribute__((section(".dma")));
static uint16_t seen[CAPTURE_CHANNELS][CAPTURE_NOTES];
static volatile uint32_t notes;
static volatile unsigned late;
static unsigned running; /* channels of the capture that runs */
static unsigned apart;   /* the edges of channel 3 are captured apart */

#define SECOND 2u /* index of channel 3, the second line of a signal */
#define SPARE 3u  /* index of channel 4, whose timer channel takes the falling edges of channel 3 */

struct capture capture[CAPTURE_CHANNELS];

/* Connects the stream of a channel to its timer channel. Returns the bits for
 * the stream's CR register.
 */
static uint32_t route(unsigned channel)
{
#if defined(STM32F767xx)
	(void)channel;
	return 5u << DMA_SxCR_CHSEL_Pos; /* the TIM3 channels on streams 4, 5, 7 and 2 */
#elif defined(STM32H743xx)
	(DMAMUX1_Channel0 + line[channel].number)->CCR = 23u + channel; /* TIM3_CH1 to TIM3_CH4 */
	return 0;
#endif
}

void capture_init(void)
{
	RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
#if defined(STM32F767xx)
	RCC->APB1ENR |= RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN;
	(void)RCC->APB1ENR; /* the clocks run before the next access */
#elif defined(STM32H743xx)
	RCC->AHB2ENR |= RCC_AHB2ENR_D2SRAM1EN; /* holds the captured values */
	RCC->APB1LENR |= RCC_APB1LENR_TIM3EN | RCC_APB1LENR_TIM4EN;
	(void)RCC->APB1LENR;
#endif
	NVIC_EnableIRQ(TIM3_IRQn);
	NVIC_EnableIRQ(TIM4_IRQn);
}

/* Stops the timers and the streams. */
static void halt(void)
{
	TIM3->CCER = 0;
	TIM3->DIER = 0;
	TIM4->DIER = 0;
	TIM3->CR1 = 0;
	TIM4->CR1 = 0;
	__DSB();
	__ISB(); /* a pending interrupt runs before the next statement */
	for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
		line[i].stream->CR &= ~DMA_SxCR_EN;
		while (line[i].stream->CR & DMA_SxCR_EN) {
		}
	}
}

/* Sets a timer to count the capture clock from 0 to 0xFFFF. */
static void counter(TIM_TypeDef *timer)
{
	timer->PSC = PRESCALER;
	timer->ARR = 0xFFFFu;
	timer->CR1 = TIM_CR1_URS; /* only an overflow counts as an update */
	timer->EGR = TIM_EGR_UG;  /* loads the prescaler and clears the counter */
	timer->SR = 0;
}

void capture_start(unsigned channels, unsigned high)
{
	uint32_t enable = 0, request = 0;
	unsigned levels, used;

	halt();
	board_pulls(channels, high); /* first: a line that floated has settled when the timers start */
	running = channels;
	apart = ((channels >> SECOND) & 1u) != 0u && ((channels >> SPARE) & 1u) == 0u;
	used = channels | (apart ? 1u << SPARE : 0u);
	notes = 0;
	late = 0;
	counter(TIM3);
	counter(TIM4);
	TIM4->CNT = TRACE_HALF;
	/* Each timer channel on its own input, no filter; with the edges of
	 * channel 3 apart, timer channel 4 on the input of channel 3.
	 */
	TIM3->CCMR1 = TIM_CCMR1_CC1S_0 | TIM_CCMR1_CC2S_0;
	TIM3->CCMR2 = TIM_CCMR2_CC3S_0 | (apart ? TIM_CCMR2_CC4S_1 : TIM_CCMR2_CC4S_0);
	for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
		DMA_Stream_TypeDef *stream = line[i].stream;

		if (((used >> i) & 1u) == 0u) {
			continue;
		}
		*line[i].clear = STREAM_FLAGS << line[i].shift;
		stream->PAR = (uint32_t)line[i].latch;
		stream->M0AR = (uint32_t)value[i];
		stream->NDTR = CAPTURE_EDGES;
		/* 16-bit values from the timer to memory. Edges that come together
		 * are stored one after the other, the marker first: a short call
		 * or a short pause between two calls puts its edges closer
		 * together than those of a signal.
		 */
		stream->CR = route(i) | (i == CAPTURE_MARKER - 1u ? DMA_SxCR_PL : DMA_SxCR_PL_1) |
			     DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0 | DMA_SxCR_MINC;
		stream->CR |= DMA_SxCR_EN;
		/* Both edges; apart: the rising ones here, the falling ones there. */
		enable |= !apart || i < SECOND ? line[i].enable :
			  i == SECOND ? TIM_CCER_CC3E : TIM_CCER_CC4E | TIM_CCER_CC4P;
		request |= line[i].request;
	}
	TIM3->SR = 0;
	/* A note at the overflow of TIM3 and one at that of TIM4, in its middle. */
	TIM3->DIER = request | TIM_DIER_UIE;
	TIM4->DIER = TIM_DIER_UIE;
	levels = board_pins();
	TIM3->CCER = enable;
	TIM4->CR1 = TIM_CR1_URS | TIM_CR1_CEN;
	TIM3->CR1 = TIM_CR1_URS | TIM_CR1_CEN;
	for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
		capture[i].first = (levels >> i) & 1u;
	}
}

/* Fills a trace with what the stream of a timer channel has stored. Returns
 * the flags of that capture.
 */
static unsigned stored(unsigned i, struct trace *trace)
{
	uint32_t left = line[i].stream->NDTR;

	trace->value = value[i];
	trace->seen = seen[i];
	trace->edges = CAPTURE_EDGES - left;
	trace->notes = notes;
	return (left == 0u ? CAPTURE_FULL : 0u) |
	       ((TIM3->SR & line[i].lost) != 0u ? CAPTURE_LOST : 0u) |
	       (((*line[i].state >> line[i].shift) & STREAM_ERRORS) != 0u ? CAPTURE_FAULT : 0u) |
	       (late ? CAPTURE_LATE : 0u);
}

void capture_stop(void)
{
	unsigned levels, channels = running;

	if (channels == 0u) {
		return;
	}
	running = 0;
	halt();
	levels = board_pins();
	for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
		struct capture *c = &capture[i];
		struct trace_walk walk;
		uint32_t time;

		c->trace = (struct trace){ value[i], seen[i], 0, notes };
		c->falls = (struct trace){ 0, 0, 0, 0 };
		c->flags = 0;
		c->edges = 0;
		c->last = (levels >> i) & 1u;
		if (((channels >> i) & 1u) == 0u) {
			continue;
		}
		c->flags = stored(i, &c->trace);
		if (apart && i == SECOND) {
			c->flags |= stored(SPARE, &c->falls);
		}
		trace_walk_start(&walk, &c->trace, c->falls.value != 0 ? &c->falls : 0, c->first);
		while (trace_walk_next(&walk, &time)) {
			c->edges++;
		}
	}
}

/* Half a period has passed: notes how many edges each channel has so far. */
static void note(void)
{
	uint32_t whole = TIM3->SR & TIM_SR_UIF, half = TIM4->SR & TIM_SR_UIF;

	TIM3->SR = ~whole; /* a written 0 clears a flag, a written 1 leaves it */
	TIM4->SR = ~half;
	if ((whole != 0u && half != 0u) || notes == CAPTURE_NOTES) {
		late = 1;
		TIM3->DIER &= ~TIM_DIER_UIE;
		TIM4->DIER = 0;
	} else if (whole != 0u || half != 0u) {
		for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
			seen[i][notes] = (uint16_t)(CAPTURE_EDGES - line[i].stream->NDTR);
		}
		notes++;
	}
}

void TIM3_IRQHandler(void)
{
	note();
}

void TIM4_IRQHandler(void)
{
	note();
}
