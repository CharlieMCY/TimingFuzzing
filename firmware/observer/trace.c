/* Edge times of a capture and their text form: see trace.h. */
#include "trace.h"

uint32_t trace_time(const struct trace *trace, uint32_t edge, uint32_t *note)
{
	uint32_t low;

	while (*note < trace->notes && trace->seen[*note] <= edge) {
		(*note)++;
	}
	/* The edge came after `*note` notes and before the next one. Its time is
	 * therefore less than a quarter period before tick *note * TRACE_HALF and
	 * less than three quarters after it: in a span of one period, where the
	 * 16-bit value fixes the time. `low` is the start of the span plus one
	 * period, which keeps it above zero.
	 */
	low = *note * TRACE_HALF + 3u * TRACE_HALF / 2u;
	return low + ((trace->value[edge] - low) & 0xFFFFu) - 2u * TRACE_HALF;
}

void trace_walk_start(struct trace_walk *walk, const struct trace *rise, const struct trace *fall,
		      unsigned level)
{
	walk->rise = rise;
	walk->fall = fall;
	walk->r = walk->f = 0;
	walk->note_r = walk->note_f = 0;
	walk->level = level;
}

int trace_walk_next(struct trace_walk *walk, uint32_t *time)
{
	if (walk->fall == 0) {
		if (walk->r == walk->rise->edges) {
			return 0;
		}
		*time = trace_time(walk->rise, walk->r++, &walk->note_r);
		return 1;
	}
	for (;;) {
		int r = walk->r < walk->rise->edges, f = walk->f < walk->fall->edges;
		uint32_t rises = 0, falls = 0;
		unsigned up;

		if (!r && !f) {
			return 0;
		}
		if (r) {
			rises = trace_time(walk->rise, walk->r, &walk->note_r);
		}
		if (f) {
			falls = trace_time(walk->fall, walk->f, &walk->note_f);
		}
		/* The earlier edge is next; of two in one tick, the one that changes the level. */
		up = !f || (r && (rises < falls || (rises == falls && walk->level == 0u)));
		if (up) {
			walk->r++;
		} else {
			walk->f++;
		}
		if (up != walk->level) {
			walk->level = up;
			*time = up ? rises : falls;
			return 1;
		}
	}
}

unsigned trace_text(uint32_t value, char *text)
{
	static const char digit[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	unsigned length = 0;

	do {
		uint32_t part = value & 31u;

		value >>= 5;
		text[length++] = digit[part | (value != 0u ? 32u : 0u)];
	} while (value != 0u);
	return length;
}
