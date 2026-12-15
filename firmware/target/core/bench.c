/* Target firmware core: see bench.h. */
#include "bench.h"
#include "control.h"
#include "probe.h"
#include "proto.h"

static const struct bench_config *config;

void proto_tx(uint8_t byte)
{
	control_tx(byte);
}

static void ping(void)
{
	proto_begin();
	proto_text("T ");
	proto_u32(PROTO_VERSION);
	proto_text(" ");
	proto_text(config->build);
	proto_text(" ");
	proto_u32(config->cpu_hz);
	proto_end();
}

static void mark(const char *value)
{
	uint32_t level;

	switch (proto_number(value, 0, 1, &level)) {
	case PROTO_NUMBER_OK:
		if (level) {
			marker_high();
		} else {
			marker_low();
		}
		proto_reply("OK");
		break;
	case PROTO_NUMBER_RANGE:
		proto_error(0, "RANGE");
		break;
	default:
		proto_error(0, "UNKNOWN");
		break;
	}
}

static void run(unsigned count, char **field)
{
	if (count == 1u && proto_is(field[0], "PING")) {
		ping();
	} else if (count == 2u && proto_is(field[0], "MARK")) {
		mark(field[1]);
	} else {
		proto_error(0, "UNKNOWN");
	}
}

void bench_main(const struct bench_config *cfg)
{
	static struct proto_line line;

	config = cfg;
	marker_init();
	control_init(cfg->control_clock_hz);
	for (;;) {
		uint8_t byte = 0;
		unsigned rx = control_rx(&byte);

		if (proto_feed(&line, rx, byte)) {
			run(line.count, line.field);
		}
	}
}
