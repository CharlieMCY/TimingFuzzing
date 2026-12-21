/* Edge capture: TIM3 latches its counter at every edge of its inputs, and DMA
 * stores the values, so no edge waits for the CPU.
 */
#ifndef CAPTURE_H
#define CAPTURE_H

#include <stdint.h>

#include "trace.h"

#define CAPTURE_HZ 16000000u /* counter rate */
#define CAPTURE_CHANNELS 4u
#define CAPTURE_MARKER 2u    /* channel of the marker (docs/protocol.md) */
#define CAPTURE_EDGES 16384u /* stored per channel */
#define CAPTURE_NOTES 4096u  /* half periods of the counter: 8 s */

/* Flags of a channel. With any of them the capture is not complete. */
#define CAPTURE_FULL 1u  /* CAPTURE_EDGES edges are stored: later ones are missing */
#define CAPTURE_LOST 2u  /* an edge came before the one before it was stored */
#define CAPTURE_FAULT 4u /* DMA error */
#define CAPTURE_LATE 8u  /* a note came late or the notes ran out: times are wrong */

struct capture {
	struct trace trace;   /* the edges: all of them, or only the rising ones */
	struct trace falls;   /* the falling edges, when they are captured apart; else its `value` is 0 */
	uint32_t edges;       /* number of edges of the line */
	unsigned flags;
	unsigned first, last; /* level when the capture started and when it stopped */
};

/* Filled by capture_stop(), valid until the next capture_start(). A channel
 * that was not captured has no edges.
 */
extern struct capture capture[CAPTURE_CHANNELS];

void capture_init(void);

/* Drops the last capture and starts a new one of the channels in `channels`:
 * bit 0 stands for channel 1. The line of a channel in `high` rests high, the
 * others rest low. The input of each captured channel is pulled to this level,
 * so a line that the target does not drive between two transfers keeps it,
 * whatever happens on the wires next to it. The other inputs are left alone.
 *
 * Channel 3 without channel 4 is captured with its rising and its falling
 * edges apart, on the timer channels 3 and 4. A pulse shorter than the time to
 * store an edge then loses no edge: each of its two edges has its own place.
 */
void capture_start(unsigned channels, unsigned high);

/* Stops a running capture. */
void capture_stop(void);

#endif
