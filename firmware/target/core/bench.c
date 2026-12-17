/* Target firmware core: answers the bench protocol (docs/protocol.md) and runs
 * lists of driver calls with chosen gaps. It sees the driver only through
 * adapter.h. Times are CPU cycles of the DWT cycle counter.
 */
#include <stm32l4xx.h>

#include "adapter.h"
#include "control.h"
#include "probe.h"
#include "proto.h"

#define STEPS_MAX 6u
#define NOTES_MAX 48u

struct step {
	uint32_t call, size, gap;
};

static uint8_t data[STEPS_MAX][ADAPTER_SIZE_MAX];
static struct {
	uint32_t in, out;
	int32_t rc;
} result[STEPS_MAX];
static struct {
	char kind[2];
	int32_t owner, amount;
	uint32_t cycle;
} note[NOTES_MAX];
static volatile uint32_t notes, lost;
static uint32_t t0, speed_now;

void proto_tx(uint8_t byte)
{
	control_tx(byte);
}

void bench_note(char kind, const void *buffer, int32_t amount)
{
	uint32_t cycle = DWT->CYCCNT, mask = __get_PRIMASK();
	uint32_t offset = (uint32_t)buffer - (uint32_t)data;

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

static void wait_from(uint32_t start, uint32_t cycles)
{
	while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
	}
}

static void field(int32_t value)
{
	proto_text(" ");
	proto_i32(value);
}

static void run(uint32_t id, uint32_t speed, uint32_t settle, const struct step *step, unsigned steps)
{
	uint32_t last;

	if (speed != speed_now && adapter_speed(speed) != 0) {
		proto_error(id, "STATE");
		return;
	}
	speed_now = speed;
	notes = lost = 0;
	t0 = last = DWT->CYCCNT;
	for (unsigned i = 0; i < steps; i++) {
		wait_from(last, step[i].gap);
		marker_high();
		result[i].in = DWT->CYCCNT - t0;
		result[i].rc = adapter_calls[step[i].call](data[i], step[i].size);
		last = DWT->CYCCNT;
		marker_low();
		result[i].out = last - t0;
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

/* Reads `call:size:gap,...`. Returns 0 on success. */
static int read_steps(char *text, struct step *step, unsigned *steps)
{
	for (*steps = 0; text != 0; (*steps)++) {
		char *next = cut(text, ','), *size = cut(text, ':'), *gap = size != 0 ? cut(size, ':') : 0;
		struct step *s = &step[*steps];

		if (*steps == STEPS_MAX || gap == 0 ||
		    proto_number(text, 0, adapter_call_count - 1u, &s->call) != PROTO_NUMBER_OK ||
		    proto_number(size, 0, ADAPTER_SIZE_MAX, &s->size) != PROTO_NUMBER_OK ||
		    proto_number(gap, 0, 80000000u, &s->gap) != PROTO_NUMBER_OK) {
			return -1;
		}
		text = next;
	}
	return 0;
}

static void ping(void)
{
	proto_begin();
	proto_text("T ");
	proto_u32(PROTO_VERSION);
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
	if (level) {
		marker_high();
	} else {
		marker_low();
	}
	proto_reply("OK");
}

static void handle(unsigned count, char **text)
{
	struct step step[STEPS_MAX];
	uint32_t id, speed, settle;
	unsigned steps;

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
		   read_steps(text[4], step, &steps) != 0) {
		proto_error(id, "RANGE");
	} else {
		run(id, speed, settle, step, steps);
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
			data[i][j] = (uint8_t)(0x40u * i + j);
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
