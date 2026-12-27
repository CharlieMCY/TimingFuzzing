/* The core of the target firmware: the same for every driver. It takes the
 * calls of a round from the host, makes them, puts an edge on the marker at
 * the entry and at the return of each call, stores what the driver tells, and
 * sends what it saw.
 *
 *   PING     T 2 <build> <cycles in a second>
 *   SPEED <hz>
 *            S <hz>. The adapter sets the clock rate of the peripheral, if it
 *            is another one than before. It is a step of its own, between two
 *            rounds: nothing that the setting does falls into a round.
 *   RUN <id> <wait> <call>:<size>:<data>:<gap>:<masked>:<callback>,...
 *            R <id> <calls> <notifications> <lost>, then for each call: the
 *            cycle counter just before the edge of its entry, the cycles to
 *            the reading just after that edge, the same two for its return,
 *            1 if it was made in a callback, and its return value, `-` if the
 *            adapter did not make it.
 *            Then a line for each notification:
 *            N <id> <time> <request> <amount> <name>, with `-` for a request
 *            or an amount that the notification does not tell.
 *
 * A call of a round:
 *   call      its number in adapter_calls
 *   size      data units of its request
 *   data      the value that its buffer holds in every data unit
 *   gap       cycles from the return of the call before to its entry, for the
 *             first call from the start of the round
 *   masked    interrupts are masked for the last `masked` cycles of the gap
 *             and during the call; 0: they are not masked
 *   callback  1: the call is made in the first callback that tells something
 *             after the entry of the call before, `gap` cycles after that
 *             callback has told it. If none comes in `wait` cycles after the
 *             last return, the main program makes the call.
 *
 * After the return of the last call the round goes on for `wait` cycles. All
 * times are in cycles and count from the start of the round.
 */
#include "adapter.h"
#include "control.h"
#include "probe.h"
#include "proto.h"

#define CALLS_MAX 9u
#define NOTES_MAX 1024u /* far more than a round has: the memory has room for them */
#define NOBODY CALLS_MAX
#define MOST 0xffffffffu

struct step {
	uint32_t call, size, gap, masked, callback;
};

struct seen {
	uint32_t entry, entry_width, back, back_width;
	int32_t value;
	uint32_t callback;      /* the call was made in a callback */
	volatile uint32_t done; /* the call has returned */
};

/* A notification. The name stays where the adapter has it. */
struct note {
	const char *name;
	uint32_t cycle;
	int32_t request, amount;
};

static struct step step[CALLS_MAX];
static struct seen seen[CALLS_MAX];
static uint8_t data[CALLS_MAX][ADAPTER_SIZE_MAX];
static struct note note[NOTES_MAX];
static volatile uint32_t notes, lost;
static volatile unsigned waiting = NOBODY; /* the step that the next callback makes */
static volatile uint32_t last;             /* time of the last return */
static volatile uint32_t running;          /* a round is under way */
static unsigned steps;
static uint32_t start, marker, speed_now;
static int ready;

void proto_tx(uint8_t byte)
{
	control_tx(byte);
}

static void number(uint32_t value)
{
	proto_text(" ");
	proto_u32(value);
}

/* A number that is left out if it is negative. */
static void told(int32_t value)
{
	if (value < 0) {
		proto_text(" -");
	} else {
		number((uint32_t)value);
	}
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
		const uint32_t digit = (uint32_t)(*at - '0');

		if (digit > most || result > (most - digit) / 10u) {
			return 0;
		}
		result = result * 10u + digit;
	}
	*text = at;
	*value = result;
	return 1;
}

/* Takes the calls of a round from their text. Returns their number, 0 if the text is no list of calls. */
static unsigned steps_of(const char *text)
{
	const uint32_t most[] = { adapter_call_count - 1u, ADAPTER_SIZE_MAX, 255u, MOST, MOST, 1u };
	unsigned count = 0;

	for (;;) {
		uint32_t value[6];

		for (unsigned k = 0; k < 6u; k++) {
			if ((k != 0u && *text++ != ':') || !read(&text, most[k], &value[k])) {
				return 0;
			}
		}
		/* The masked time is a part of the gap, and the first call has no call before it. */
		if (count == CALLS_MAX || value[4] > value[3] || (count == 0u && value[5] != 0u)) {
			return 0;
		}
		step[count] = (struct step){ value[0], value[1], value[3], value[4], value[5] };
		for (unsigned k = 0; k < ADAPTER_SIZE_MAX; k++) {
			data[count][k] = (uint8_t)value[2];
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

static void spin(uint32_t from, uint32_t cycles)
{
	while ((uint32_t)(probe_cycle() - from) < cycles) {
	}
}

/* Makes the call of step i, its gap after `from`. */
static void make(unsigned i, uint32_t from, uint32_t callback)
{
	const struct step *s = &step[i];
	const unsigned next = i + 1u < steps && step[i + 1u].callback ? i + 1u : NOBODY;
	const uint32_t masked = callback ? 0u : s->masked;
	uint32_t before = 0, mask, first, second;

	if (masked) {
		spin(from, s->gap - masked);
		before = probe_mask();
	}
	spin(from, s->gap);
	mask = probe_mask();
	marker ^= 1u;
	probe_edge(marker, &first, &second);
	seen[i].entry = first - start;
	seen[i].entry_width = second - first;
	waiting = next;
	probe_unmask(mask);
	seen[i].value = adapter_calls[s->call](data[i], s->size);
	mask = probe_mask();
	marker ^= 1u;
	probe_edge(marker, &first, &second);
	seen[i].back = first - start;
	seen[i].back_width = second - first;
	seen[i].callback = callback;
	seen[i].done = 1u;
	last = second;
	probe_unmask(mask);
	if (masked) {
		probe_unmask(before);
	}
}

static void store(const char *name, const void *buffer, int32_t amount, uint32_t cycle)
{
	const uintptr_t offset = (uintptr_t)buffer - (uintptr_t)data;
	uint32_t mask = probe_mask();

	if (running) {
		if (notes < NOTES_MAX) {
			note[notes].name = name;
			note[notes].cycle = cycle - start;
			note[notes].request = offset < sizeof(data) ? (int32_t)(offset / ADAPTER_SIZE_MAX) : -1;
			note[notes].amount = amount < 0 ? -1 : amount;
			notes++;
		} else {
			lost++;
		}
	}
	probe_unmask(mask);
}

void core_also(const char *name, const void *buffer, int32_t amount)
{
	store(name, buffer, amount, probe_cycle());
}

void core_note(const char *name, const void *buffer, int32_t amount)
{
	uint32_t cycle = probe_cycle(), mask;
	unsigned next;

	store(name, buffer, amount, cycle);
	mask = probe_mask();
	next = running ? waiting : NOBODY;
	if (next != NOBODY) {
		waiting = NOBODY;
	}
	probe_unmask(mask);
	if (next != NOBODY) {
		make(next, cycle, 1u);
	}
}

static void run(uint32_t wait)
{
	adapter_round();
	notes = lost = 0;
	waiting = NOBODY;
	for (unsigned i = 0; i < steps; i++) {
		seen[i].done = 0;
	}
	start = last = probe_cycle();
	running = 1u;
	for (unsigned i = 0; i < steps; i++) {
		if (step[i].callback) {
			uint32_t mask;
			unsigned mine;

			while (!seen[i].done && (uint32_t)(probe_cycle() - last) < wait) {
			}
			mask = probe_mask();
			mine = waiting == i;
			if (mine) {
				waiting = NOBODY;
			}
			probe_unmask(mask);
			if (!mine) { /* a callback makes it */
				while (!seen[i].done) {
				}
				continue;
			}
		}
		make(i, last, 0u);
	}
	spin(last, wait);
	running = 0u;
}

static void send(uint32_t id)
{
	proto_begin();
	proto_text("R");
	number(id);
	number(steps);
	number(notes);
	number(lost);
	for (unsigned i = 0; i < steps; i++) {
		number(seen[i].entry);
		number(seen[i].entry_width);
		number(seen[i].back);
		number(seen[i].back_width);
		number(seen[i].callback);
		proto_text(" ");
		if (seen[i].value == ADAPTER_NOT_MADE) {
			proto_text("-");
		} else {
			proto_i32(seen[i].value);
		}
	}
	proto_end();
	for (uint32_t n = 0; n < notes; n++) {
		proto_begin();
		proto_text("N");
		number(id);
		number(note[n].cycle);
		told(note[n].request);
		told(note[n].amount);
		proto_text(" ");
		proto_text(note[n].name);
		proto_end();
	}
}

static void serve(unsigned count, char **text)
{
	uint32_t id, speed, wait;

	if (count == 1u && proto_is(text[0], "PING")) {
		proto_begin();
		proto_text("T 2 " LAB_BUILD);
		number(CORE_HZ);
		proto_end();
	} else if (count == 2u && proto_is(text[0], "SPEED")) {
		if (proto_number(text[1], 1, MOST, &speed) != PROTO_NUMBER_OK) {
			proto_error(0, "RANGE");
			return;
		}
		if (!ready || (speed != speed_now && adapter_speed(speed) != 0)) {
			speed_now = 0;
			proto_error(0, "STATE");
			return;
		}
		speed_now = speed;
		proto_begin();
		proto_text("S");
		number(speed);
		proto_end();
	} else if (count == 4u && proto_is(text[0], "RUN")) {
		if (proto_number(text[1], 1, MOST, &id) != PROTO_NUMBER_OK) {
			proto_error(0, "RANGE");
			return;
		}
		steps = 0;
		if (proto_number(text[2], 0, MOST, &wait) == PROTO_NUMBER_OK) {
			steps = steps_of(text[3]);
		}
		if (steps == 0u) {
			proto_error(id, "RANGE");
			return;
		}
		if (!ready || speed_now == 0u) { /* no speed is set */
			proto_error(id, "STATE");
			return;
		}
		run(wait);
		send(id);
	} else {
		proto_error(0, "UNKNOWN");
	}
}

void core_run(void)
{
	static struct proto_line line;

	probe_init();
	speed_now = 0; /* no speed is set */
	ready = adapter_init() == 0;
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = control_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			serve(line.count, line.field);
		}
	}
}
