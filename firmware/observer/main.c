/* Observer firmware: the bench protocol of docs/protocol.md on USART1. */
#include "board.h"
#include "capture.h"
#include "proto.h"

#define VERSION 2u /* of the messages of this board */
#define ID_MAX 2147483647u
#define EDGES_PER_REPLY 256u

static uint32_t armed;   /* round of the capture, 0 before the first */
static unsigned captured; /* its channels: bit 0 stands for channel 1 */

void proto_tx(uint8_t byte)
{
	board_tx(byte);
}

static void field(uint32_t value)
{
	proto_text(" ");
	proto_u32(value);
}

/* Reads a number; replies with an error and returns 0 if it is none in the range. */
static int number(const char *text, uint32_t min, uint32_t max, uint32_t id, uint32_t *value)
{
	enum proto_number form = proto_number(text, min, max, value);

	if (form != PROTO_NUMBER_OK) {
		proto_error(id, form == PROTO_NUMBER_RANGE ? "RANGE" : "UNKNOWN");
	}
	return form == PROTO_NUMBER_OK;
}

static void ping(void)
{
	proto_begin();
	proto_text("O");
	field(VERSION);
	proto_text(" " BOARD_CHIP);
	field(CAPTURE_HZ);
	field(CAPTURE_CHANNELS);
	proto_end();
}

static void pins(void)
{
	unsigned levels = board_pins();

	proto_begin();
	proto_text("P");
	for (unsigned i = 0; i < CAPTURE_CHANNELS; i++) {
		field((levels >> i) & 1u);
	}
	proto_end();
}

/* Reads "<channel>:<level>"; replies with an error and returns 0 if the field is none. */
static int line(char *text, uint32_t id, uint32_t *channel, uint32_t *level)
{
	char *colon = text;

	while (*colon != '\0' && *colon != ':') {
		colon++;
	}
	if (*colon == '\0') {
		proto_error(id, "UNKNOWN");
		return 0;
	}
	*colon = '\0';
	return number(text, 1, CAPTURE_CHANNELS, id, channel) && number(colon + 1, 0, 1, id, level);
}

static void arm(uint32_t id, unsigned channels, unsigned high)
{
	armed = id;
	captured = channels;
	capture_start(channels, high);
	proto_begin();
	proto_text("A");
	field(id);
	proto_end();
}

/* Sends up to `most` edges of a channel from `first` on: each as the ticks since
 * the edge before it, the first edge since the start of the capture.
 */
static void get(uint32_t id, uint32_t channel, uint32_t first, uint32_t most)
{
	const struct capture *c = &capture[channel - 1u];
	uint32_t count = c->edges - first, last = 0, time = 0;
	struct trace_walk walk;

	if (count > most) {
		count = most;
	}
	trace_walk_start(&walk, &c->trace, c->falls.value != 0 ? &c->falls : 0, c->first);
	for (uint32_t edge = 0; edge < first; edge++) {
		(void)trace_walk_next(&walk, &last);
	}
	proto_begin();
	proto_text("D");
	field(id);
	field(channel);
	field(c->flags);
	field(c->first);
	field(c->last);
	field(c->edges);
	field(first);
	field(count);
	proto_text(count != 0u ? " " : " -");
	for (uint32_t edge = 0; edge < count; edge++) {
		char text[TRACE_TEXT_MAX + 1u];

		(void)trace_walk_next(&walk, &time);
		text[trace_text(time - last, text)] = '\0';
		proto_text(text);
		last = time;
	}
	proto_end();
}

static void run(unsigned count, char **text)
{
	uint32_t id, channel, first, most;

	if (count == 1u && proto_is(text[0], "PING")) {
		ping();
	} else if (count == 1u && proto_is(text[0], "PINS")) {
		pins();
	} else if (count >= 3u && proto_is(text[0], "ARM")) {
		unsigned channels = 0, high = 0;
		uint32_t level;

		if (!number(text[1], 1, ID_MAX, 0, &id)) {
			return;
		}
		for (unsigned i = 2; i < count; i++) {
			if (!line(text[i], id, &channel, &level)) {
				return;
			}
			channels |= 1u << (channel - 1u);
			high |= level << (channel - 1u);
		}
		arm(id, channels, high);
	} else if (count == 5u && proto_is(text[0], "GET")) {
		if (!number(text[1], 1, ID_MAX, 0, &id) || !number(text[2], 1, CAPTURE_CHANNELS, id, &channel) ||
		    !number(text[4], 1, EDGES_PER_REPLY, id, &most)) {
			return;
		}
		if (id != armed || ((captured >> (channel - 1u)) & 1u) == 0u) {
			proto_error(id, "STATE");
			return;
		}
		capture_stop();
		if (number(text[3], 0, capture[channel - 1u].edges, id, &first)) {
			get(id, channel, first, most);
		}
	} else {
		proto_error(0, "UNKNOWN");
	}
}

int main(void)
{
	static struct proto_line line;

	board_init();
	capture_init();
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = board_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			run(line.count, line.field);
		}
	}
}
