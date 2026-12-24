/* What the minimal programs share: one run of the calls for each delay of a range, and
 * one line of output for each range of delays with the same outcome.
 *
 *     sweep_init();
 *     for (delay = 0; delay <= 3000; delay += 4) {
 *         run_begin();
 *         ...                 the calls, with wait_cycles(cycles(), delay) between two
 *                             of them; every callback, and every return value worth
 *                             telling, calls note("...")
 *         run_end(delay);
 *     }
 *     sweep_done();
 *
 * The output begins with an empty line. One line for each range:
 * "<first delay>-<last delay>: <the notes of the run, in order>". The last line is "done".
 *
 * The program defines put(), which writes a text to its console, before it includes
 * this file. Delays are CPU cycles, counted by the cycle counter of a Cortex-M3, M4 or
 * M7. A note can come from an interrupt handler.
 */
#ifndef SWEEP_H
#define SWEEP_H

#include <stdint.h>
#include <string.h>

#define SWEEP_DEMCR  (*(volatile uint32_t *)0xE000EDFCu) /* bit 24 switches the counter unit on */
#define SWEEP_CTRL   (*(volatile uint32_t *)0xE0001000u) /* bit 0 lets the counter run */
#define SWEEP_CYCCNT (*(volatile uint32_t *)0xE0001004u)
#define SWEEP_NOTES  16u

static const char *volatile sweep_note[SWEEP_NOTES];
static volatile unsigned sweep_notes;
static char sweep_now[200], sweep_before[200]; /* outcome of this run, and of the runs before it */
static uint32_t sweep_first, sweep_last;
static int sweep_open;

static inline void sweep_init(void)
{
	SWEEP_DEMCR |= 1u << 24;
	SWEEP_CYCCNT = 0;
	SWEEP_CTRL |= 1u;
	put("\n\n"); /* an empty line after whatever the console pin has shown while the chip started */
}

static inline uint32_t cycles(void)
{
	return SWEEP_CYCCNT;
}

static inline void wait_cycles(uint32_t from, uint32_t count)
{
	while (SWEEP_CYCCNT - from < count) {
	}
}

static void note(const char *text)
{
	uint32_t mask;

	__asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(mask));
	if (sweep_notes < SWEEP_NOTES) {
		sweep_note[sweep_notes++] = text;
	}
	__asm__ volatile("msr primask, %0" : : "r"(mask));
}

static inline void run_begin(void)
{
	sweep_notes = 0;
}

static void sweep_number(uint32_t value)
{
	char text[11], *at = text + sizeof(text) - 1;

	*at = 0;
	do {
		*--at = (char)('0' + value % 10u);
		value /= 10u;
	} while (value != 0u);
	put(at);
}

static void sweep_line(void)
{
	sweep_number(sweep_first);
	put("-");
	sweep_number(sweep_last);
	put(": ");
	put(sweep_before);
	put("\n");
}

static void run_end(uint32_t delay)
{
	size_t used = 0;

	sweep_now[0] = 0;
	for (unsigned i = 0; i < sweep_notes || i == 0; i++) {
		const char *text = sweep_notes == 0 ? "nothing" : sweep_note[i];
		size_t length = strlen(text);

		if (used + length + 3 > sizeof(sweep_now)) {
			break;
		}
		if (i != 0) {
			memcpy(sweep_now + used, ", ", 2);
			used += 2;
		}
		memcpy(sweep_now + used, text, length + 1);
		used += length;
	}
	if (sweep_open && strcmp(sweep_now, sweep_before) != 0) {
		sweep_line();
		sweep_open = 0;
	}
	if (!sweep_open) {
		memcpy(sweep_before, sweep_now, sizeof(sweep_before));
		sweep_first = delay;
		sweep_open = 1;
	}
	sweep_last = delay;
}

static void sweep_done(void)
{
	if (sweep_open) {
		sweep_line();
	}
	put("done\n");
}

#endif
