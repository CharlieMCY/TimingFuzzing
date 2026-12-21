/* Edge times of a capture and their text form. The code touches no hardware,
 * so it also builds on the host (tests/test_firmware_trace.py).
 */
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

#define TRACE_HALF 0x8000u /* ticks between two notes: half a period of the 16-bit counter */
#define TRACE_TEXT_MAX 7u  /* characters of one number */

/* One channel of a capture. The counter wraps every 65536 ticks, so its value
 * at an edge is not yet a time. Every TRACE_HALF ticks the firmware notes how
 * many edges the channel has so far: seen[k] at tick (k + 1) * TRACE_HALF.
 */
struct trace {
	const uint16_t *value; /* counter value at each edge */
	const uint16_t *seen;
	uint32_t edges, notes;
};

/* Time of edge `edge` in ticks since the start of the capture. `*note` is the
 * state of a walk over rising edge numbers and starts at 0. The result is
 * right when every note is less than a quarter period late.
 */
uint32_t trace_time(const struct trace *trace, uint32_t edge, uint32_t *note);

/* A walk over the edges of one line in the order of time. All edges are in one
 * trace, or the rising ones in `rise` and the falling ones in `fall`, when the
 * capture took them apart. Then an edge that does not change the level is left
 * out: the edge before it was too short to be captured.
 */
struct trace_walk {
	const struct trace *rise, *fall; /* fall 0: all edges are in `rise` */
	uint32_t r, f;                   /* the next edge of each */
	uint32_t note_r, note_f;
	unsigned level;                  /* of the line before the next edge */
};

/* Starts a walk. `level`: of the line before its first edge. */
void trace_walk_start(struct trace_walk *walk, const struct trace *rise, const struct trace *fall,
		      unsigned level);

/* Gives the time of the next edge and returns 1; returns 0 after the last one. */
int trace_walk_next(struct trace_walk *walk, uint32_t *time);

/* Writes a number as text: 5 bits per character, the lowest first, in the
 * base64 alphabet, with 32 added to every character but the last. Returns the
 * number of characters, at most TRACE_TEXT_MAX. Adds no NUL.
 */
unsigned trace_text(uint32_t value, char *text);

#endif
