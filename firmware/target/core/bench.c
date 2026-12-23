/* Target firmware core: answers the bench protocol (docs/protocol.md) and runs
 * lists of driver calls with chosen gaps. It sees the driver only through
 * adapter.h. Times are CPU cycles of the DWT cycle counter.
 */
#include <stm32l4xx.h>

#include "adapter.h"
#include "control.h"
#include "probe.h"
#include "proto.h"

#define VERSION 2u /* of the messages of this board */
#define STEPS_MAX ADAPTER_REQUESTS
#define NOTES_MAX 64u
#define NOBODY STEPS_MAX

/* One call of a round: `gap` cycles after the return of the call before it, in
 * the main program. With `masked`, interrupts are off for the last `masked`
 * cycles of the gap and during the call, as in a critical section. With
 * `callback`, the call is made in the first callback that comes after the entry
 * of the call before it, `gap` cycles after that callback calls bench_note(). After a call
 * without data, a stop or a query, it is the first callback after its return: no
 * documentation says what a call does while a stop still runs.
 */
struct step {
	uint32_t call, size, gap, masked;
	int callback;
};

/* The buffer of call i holds first[i] + add[i] * place. The host tells from it
 * which data of which call is on the line (value_of() in host/rounds.py).
 */
static const uint8_t first[STEPS_MAX] = { 0, 42, 44, 23, 235, 210, 117, 159, 189 };
static const uint8_t add[STEPS_MAX] = { 241, 143, 3, 139, 47, 117, 113, 209, 163 };
static uint8_t data[STEPS_MAX][ADAPTER_SIZE_MAX];
static struct step step[STEPS_MAX];
static unsigned steps;
static struct {
	uint32_t in, out;
	int32_t rc;
	int callback;      /* the call was made in a callback */
	volatile int done; /* the call has returned */
} result[STEPS_MAX];
static struct {
	char kind[2];
	int32_t owner, amount;
	uint32_t cycle;
} note[NOTES_MAX];
static volatile uint32_t notes, lost;
static volatile unsigned waiting = NOBODY; /* the step that the next callback makes */
static volatile uint32_t last;             /* time of the last return */
static uint32_t t0, speed_now, marker;

void proto_tx(uint8_t byte)
{
	control_tx(byte);
}

unsigned bench_request(const void *buffer)
{
	return ((uint32_t)buffer - (uint32_t)data) / ADAPTER_SIZE_MAX;
}

static void wait_from(uint32_t start, uint32_t cycles)
{
	while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
	}
}

/* Makes the call of step i, its gap after `from`. No interrupt runs between an
 * edge of the marker and the note of its time: the observer takes the edge for
 * that time.
 */
static void make(unsigned i, uint32_t from, int callback)
{
	const struct step *s = &step[i];
	const unsigned next = i + 1u < steps && step[i + 1u].callback ? i + 1u : NOBODY;
	uint32_t mask = __get_PRIMASK();
	int masked = s->masked != 0u && !callback;

	if (masked) {
		wait_from(from, s->gap - s->masked);
		__disable_irq();
	}
	wait_from(from, s->gap);
	__disable_irq();
	marker ^= 1u;
	result[i].in = marker_in(marker) - t0;
	waiting = s->size != 0u ? next : NOBODY;
	if (!masked) {
		__set_PRIMASK(mask);
	}
	result[i].rc = adapter_calls[s->call](data[i], s->size);
	__disable_irq();
	marker ^= 1u;
	last = marker_out(marker);
	result[i].out = last - t0;
	result[i].callback = callback;
	result[i].done = 1;
	if (s->size == 0u) {
		waiting = next;
	}
	__set_PRIMASK(mask);
}

static void store(char kind, const void *buffer, int32_t amount, uint32_t cycle)
{
	uint32_t mask = __get_PRIMASK(), offset = (uint32_t)buffer - (uint32_t)data;

	__disable_irq();
	if (notes < NOTES_MAX) {
		note[notes].kind[0] = kind;
		note[notes].owner = offset < sizeof(data) ? (int32_t)(offset / ADAPTER_SIZE_MAX) : -1;
		note[notes].amount = amount;
		note[notes].cycle = cycle - t0;
		notes++;
	} else {
		lost++;
	}
	__set_PRIMASK(mask);
}

void bench_also(char kind, const void *buffer, int32_t amount)
{
	store(kind, buffer, amount, DWT->CYCCNT);
}

void bench_note(char kind, const void *buffer, int32_t amount)
{
	uint32_t cycle = DWT->CYCCNT, mask = __get_PRIMASK();
	unsigned next;

	store(kind, buffer, amount, cycle);
	__disable_irq();
	next = waiting;
	waiting = NOBODY;
	__set_PRIMASK(mask);
	if (next != NOBODY) {
		make(next, cycle, 1);
	}
}

__attribute__((weak)) void adapter_round(void)
{
}

static void field(int32_t value)
{
	proto_text(" ");
	proto_i32(value);
}

static void run(uint32_t id, uint32_t speed, uint32_t settle)
{
	uint32_t cycles = settle * (SystemCoreClock / 1000000u);

	if (speed != speed_now && adapter_speed(speed) != 0) {
		proto_error(id, "STATE");
		return;
	}
	speed_now = speed;
	adapter_round();
	notes = lost = 0;
	for (unsigned i = 0; i < steps; i++) {
		result[i].done = 0;
	}
	t0 = last = DWT->CYCCNT;
	for (unsigned i = 0; i < steps; i++) {
		if (step[i].callback) {
			int mine;

			/* A callback makes this call. If none comes in the time in
			 * which every request ends, the main program does.
			 */
			while (!result[i].done && (uint32_t)(DWT->CYCCNT - last) < cycles) {
			}
			__disable_irq();
			mine = waiting == i;
			if (mine) {
				waiting = NOBODY;
			}
			__enable_irq();
			if (!mine) {
				while (!result[i].done) {
				}
				continue;
			}
		}
		make(i, last, 0);
	}
	for (uint32_t us = 0; us < settle; us++) {
		wait_from(DWT->CYCCNT, SystemCoreClock / 1000000u);
	}

	proto_begin();
	proto_text("R");
	field((int32_t)id);
	field((int32_t)steps);
	for (unsigned i = 0; i < steps; i++) {
		field((int32_t)result[i].in);
		field((int32_t)result[i].out);
		field(result[i].rc);
		field(result[i].callback);
	}
	field((int32_t)lost);
	field((int32_t)notes);
	for (uint32_t i = 0; i < notes; i++) {
		proto_text(" ");
		proto_text(note[i].kind);
		field(note[i].owner);
		field(note[i].amount);
		field((int32_t)note[i].cycle);
	}
	proto_end();
}

/* Cuts text at the first mark; returns the rest, or 0 without one. */
static char *cut(char *text, char mark)
{
	while (*text != '\0' && *text != mark) {
		text++;
	}
	if (*text == '\0') {
		return 0;
	}
	*text = '\0';
	return text + 1;
}

/* Reads `call:size:gap:masked,...`, with `c` for a call in a callback. Returns 0 on success. */
static int read_steps(char *text)
{
	for (steps = 0; text != 0; steps++) {
		char *next = cut(text, ','), *size = cut(text, ':'), *gap = size != 0 ? cut(size, ':') : 0;
		char *masked = gap != 0 ? cut(gap, ':') : 0;
		struct step *s = &step[steps];

		if (steps == STEPS_MAX || masked == 0 ||
		    proto_number(text, 0, adapter_call_count - 1u, &s->call) != PROTO_NUMBER_OK ||
		    proto_number(size, 0, ADAPTER_SIZE_MAX, &s->size) != PROTO_NUMBER_OK ||
		    proto_number(gap, 0, 80000000u, &s->gap) != PROTO_NUMBER_OK) {
			return -1;
		}
		s->callback = proto_is(masked, "c");
		s->masked = 0;
		if (s->callback ? steps == 0u : proto_number(masked, 0, s->gap, &s->masked) != PROTO_NUMBER_OK) {
			return -1; /* no callback can come before the first call */
		}
		text = next;
	}
	return 0;
}

static void ping(void)
{
	proto_begin();
	proto_text("T ");
	proto_u32(VERSION);
	proto_text(" " LAB_BUILD " ");
	proto_u32(SystemCoreClock);
	proto_end();
}

static void mark(const char *value)
{
	uint32_t level;
	enum proto_number form = proto_number(value, 0, 1, &level);

	if (form != PROTO_NUMBER_OK) {
		proto_error(0, form == PROTO_NUMBER_RANGE ? "RANGE" : "UNKNOWN");
		return;
	}
	marker = level;
	marker_set(level);
	proto_reply("OK");
}

static void handle(unsigned count, char **text)
{
	uint32_t id, speed, settle;

	if (count == 1u && proto_is(text[0], "PING")) {
		ping();
	} else if (count == 2u && proto_is(text[0], "MARK")) {
		mark(text[1]);
	} else if (count == 1u && proto_is(text[0], "RESET")) {
		proto_reply("OK");
		wait_from(DWT->CYCCNT, SystemCoreClock / 100u); /* the reply leaves first */
		NVIC_SystemReset();
	} else if (count != 5u || !proto_is(text[0], "RUN")) {
		proto_error(0, "UNKNOWN");
	} else if (proto_number(text[1], 1, 2147483647u, &id) != PROTO_NUMBER_OK) {
		proto_error(0, "RANGE");
	} else if (proto_number(text[2], 1, 80000000u, &speed) != PROTO_NUMBER_OK ||
		   proto_number(text[3], 0, 1000000u, &settle) != PROTO_NUMBER_OK ||
		   read_steps(text[4]) != 0) {
		proto_error(id, "RANGE");
	} else {
		run(id, speed, settle);
	}
}

int main(void)
{
	static struct proto_line line;

	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	SystemCoreClockUpdate();
	for (unsigned i = 0; i < STEPS_MAX; i++) {
		for (unsigned j = 0; j < ADAPTER_SIZE_MAX; j++) {
			data[i][j] = (uint8_t)(first[i] + add[i] * j);
		}
	}
	marker_init();
	control_init(SystemCoreClock); /* PCLK2 = HCLK on this board */
	if (adapter_init() != 0) {
		proto_error(0, "INIT");
	}
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = control_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			handle(line.count, line.field);
		}
	}
	return 0;
}
