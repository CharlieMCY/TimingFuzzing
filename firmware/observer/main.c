/* Observer firmware: the bench protocol of docs/protocol.md on USART1. */
#include "board.h"
#include "proto.h"

#define TIMER_HZ 4000000u

void proto_tx(uint8_t byte)
{
	board_tx(byte);
}

static void ping(void)
{
	proto_begin();
	proto_text("O ");
	proto_u32(PROTO_VERSION);
	proto_text(" " BOARD_CHIP " ");
	proto_u32(TIMER_HZ);
	proto_end();
}

static void pins(void)
{
	unsigned levels = board_pins();

	proto_begin();
	proto_text("P ");
	proto_u32(levels & 1u);
	proto_text(" ");
	proto_u32(levels >> 1);
	proto_end();
}

static void run(unsigned count, char **field)
{
	if (count == 1u && proto_is(field[0], "PING")) {
		ping();
	} else if (count == 1u && proto_is(field[0], "PINS")) {
		pins();
	} else {
		proto_error(0, "UNKNOWN");
	}
}

int main(void)
{
	static struct proto_line line;

	board_init();
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = board_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			run(line.count, line.field);
		}
	}
}
