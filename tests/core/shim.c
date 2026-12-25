/* Host build of firmware/target/core/core.c for tests/test_firmware_core.py: a
 * cycle counter that goes on by one with each reading, interrupts that come at
 * chosen cycles and tell a notification, and an adapter with one call that
 * takes one cycle for each data unit.
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "adapter.h"
#include "control.h"
#include "probe.h"
#include "proto.h"

#define EVENTS_MAX 2048u

static struct {
	uint32_t at;     /* the cycle from which the interrupt is pending */
	const char *name;
	int call;        /* the call, by the order in which the calls are made, whose buffer it names; -1: none */
	int32_t amount;
	int also;        /* told with core_also(), and the next event in the same interrupt */
} event[EVENTS_MAX];
static unsigned events, next_event;
static uint32_t cycle, masked, in_interrupt;
static const void *buffer[64];
static unsigned calls;
static int32_t result[64];
static int speed_result, init_result;
static char out[1 << 17], log_text[1 << 16];
static size_t out_length, log_length;
static const char *input;
static jmp_buf done;

static void note(const char *format, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	log_length += (size_t)snprintf(log_text + log_length, sizeof(log_text) - log_length, format, a, b, c, d);
}

/* Runs the interrupts that are pending, unless interrupts are masked or one runs. */
static void fire(void)
{
	while (!masked && !in_interrupt && next_event < events && cycle >= event[next_event].at) {
		in_interrupt = 1;
		for (;;) {
			unsigned k = next_event++;
			const void *named = event[k].call >= 0 && (unsigned)event[k].call < calls ? buffer[event[k].call] : 0;

			if (!event[k].also) {
				core_note(event[k].name, named, event[k].amount);
				break;
			}
			core_also(event[k].name, named, event[k].amount);
		}
		in_interrupt = 0;
	}
}

uint32_t probe_cycle(void)
{
	uint32_t now = ++cycle;

	fire();
	return now;
}

uint32_t probe_mask(void)
{
	uint32_t before = masked;

	masked = 1;
	return before;
}

void probe_unmask(uint32_t mask)
{
	masked = mask;
	fire();
}

void probe_edge(uint32_t level, uint32_t *first, uint32_t *second)
{
	*first = ++cycle;
	cycle += 3u;
	*second = cycle;
	note("edge %u %u\n", level, *first, 0, 0);
}

static int32_t call(uint8_t *data, uint32_t size)
{
	unsigned mine = calls++;

	buffer[mine] = data;
	note("call %u %u %u %u\n", size, data[0], data[ADAPTER_SIZE_MAX - 1u], masked);
	for (uint32_t k = 0; k < size; k++) {
		(void)probe_cycle();
	}
	return result[mine];
}

const adapter_call adapter_calls[] = { call, call };
const unsigned adapter_call_count = 2;

int adapter_init(void)
{
	return init_result;
}

int adapter_speed(uint32_t hz)
{
	note("speed %u\n", hz, 0, 0, 0);
	return speed_result;
}

void adapter_round(void)
{
	note("round %u\n", calls, 0, 0, 0);
}

unsigned control_rx(uint8_t *byte)
{
	if (*input == '\0') {
		longjmp(done, 1);
	}
	*byte = (uint8_t)*input++;
	return PROTO_RX_BYTE;
}

void control_tx(uint8_t byte)
{
	if (out_length < sizeof(out) - 1u) {
		out[out_length++] = (char)byte;
	}
}

/* A new start: no events, every call returns 0. */
void shim_reset(int init, int speed)
{
	events = next_event = calls = 0;
	cycle = masked = in_interrupt = 0;
	out_length = log_length = 0;
	memset(result, 0, sizeof(result));
	init_result = init;
	speed_result = speed;
}

void shim_result(unsigned call_number, int32_t value)
{
	result[call_number] = value;
}

/* `name` has to stay valid. Events are given in the order of their cycles. */
void shim_event(uint32_t at, const char *name, int call_number, int32_t amount, int also)
{
	event[events].at = at;
	event[events].name = name;
	event[events].call = call_number;
	event[events].amount = amount;
	event[events].also = also;
	events++;
}

/* Starts the core and gives it the request lines of `text`. Returns what it sent. */
const char *shim_run(const char *text)
{
	input = text;
	if (setjmp(done) == 0) {
		core_run();
	}
	out[out_length] = '\0';
	return out;
}

const char *shim_log(void)
{
	log_text[log_length] = '\0';
	return log_text;
}
