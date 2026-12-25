/* The core of the target firmware: the same for every driver. It takes the
 * calls of a round from the host, makes them at their gaps, puts an edge on the
 * marker at the entry and at the return of each call, and sends what it saw.
 *
 *   PING                         T 1 <build> <cycles in a second>
 *   RUN <id> <call>:<size>:<gap>,...
 *                                R <id> <calls>, then for each call: the cycle
 *                                counter just before the edge of its entry, the
 *                                cycles to the reading just after that edge, the
 *                                same two for its return, and its return value
 *
 * A gap is in cycles and counts from the return of the call before, for the
 * first call from the start of the round. The readings count from that start.
 */
#include "adapter.h"
#include "board.h"
#include "probe.h"
#include "proto.h"

#define CALLS_MAX 9u

struct step {
	uint32_t call, size, gap;
};

struct seen {
	uint32_t entry, entry_width, back, back_width;
	int32_t value;
};

static struct step step[CALLS_MAX];
static struct seen seen[CALLS_MAX];
static uint8_t data[CALLS_MAX][ADAPTER_SIZE_MAX];

void proto_tx(uint8_t byte)
{
	board_tx(byte);
}

static void number(uint32_t value)
{
	proto_text(" ");
	proto_u32(value);
}

/* Reads a decimal number up to `most`, and moves to the character after it. */
static int read(const char **text, uint32_t most, uint32_t *value)
{
	uint32_t result = 0;
	const char *at = *text;

	if (*at < '0' || *at > '9') {
		return 0;
	}
	for (; *at >= '0' && *at <= '9'; at++) {
		if (result > (most - (uint32_t)(*at - '0')) / 10u) {
			return 0;
		}
		result = result * 10u + (uint32_t)(*at - '0');
	}
	*text = at;
	*value = result;
	return 1;
}

/* The steps of a round: <call>:<size>:<gap>, with commas between them. Returns their number, 0 if the text is no such list. */
static unsigned steps_of(const char *text)
{
	unsigned count = 0;

	for (;;) {
		struct step *s = &step[count];

		if (count == CALLS_MAX || !read(&text, adapter_call_count - 1u, &s->call) || *text++ != ':' ||
		    !read(&text, ADAPTER_SIZE_MAX, &s->size) || *text++ != ':' || !read(&text, 0xffffffffu, &s->gap)) {
			return 0;
		}
		count++;
		if (*text == '\0') {
			return count;
		}
		if (*text++ != ',') {
			return 0;
		}
	}
}

static void make(unsigned count)
{
	uint32_t second, start = probe_cycle(), last = start;

	for (unsigned i = 0; i < count; i++) {
		while ((uint32_t)(probe_cycle() - last) < step[i].gap) {
		}
		probe_edge(1, &seen[i].entry, &second);
		seen[i].entry_width = second - seen[i].entry;
		seen[i].value = adapter_calls[step[i].call](data[i], step[i].size);
		probe_edge(0, &seen[i].back, &second);
		seen[i].back_width = second - seen[i].back;
		last = second;
		seen[i].entry -= start;
		seen[i].back -= start;
	}
}

static void serve(unsigned count, char **text)
{
	uint32_t id;
	unsigned calls;

	if (count == 1u && proto_is(text[0], "PING")) {
		proto_begin();
		proto_text("T 1 " BUILD);
		number(BOARD_CPU_HZ);
		proto_end();
	} else if (count == 3u && proto_is(text[0], "RUN")) {
		if (proto_number(text[1], 1, 0xffffffffu, &id) != PROTO_NUMBER_OK) {
			proto_error(0, "RANGE");
			return;
		}
		calls = steps_of(text[2]);
		if (calls == 0u) {
			proto_error(id, "RANGE");
			return;
		}
		make(calls);
		proto_begin();
		proto_text("R");
		number(id);
		number(calls);
		for (unsigned i = 0; i < calls; i++) {
			number(seen[i].entry);
			number(seen[i].entry_width);
			number(seen[i].back);
			number(seen[i].back_width);
			proto_text(" ");
			proto_i32(seen[i].value);
		}
		proto_end();
	} else {
		proto_error(0, "UNKNOWN");
	}
}

void core_run(void)
{
	static struct proto_line line;

	probe_init();
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = board_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			serve(line.count, line.field);
		}
	}
}
