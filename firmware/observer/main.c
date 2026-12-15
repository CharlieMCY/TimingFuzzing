/* Observer firmware: the control protocol of docs/protocol.md on USART1. */
#include "board.h"

#define PROTOCOL 1u
#define TIMER_HZ 4000000u
#define REQUEST_MAX 96u
#define CTRL_C 0x03u

static char request[REQUEST_MAX + 1];
static unsigned length;
static int too_long; /* more than REQUEST_MAX bytes before the LF */
static int damaged;  /* a receive error occurred since the request began */

static int same(const char *a, const char *b)
{
	while (*a != '\0' && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

static uint16_t crc;

/* Sends one reply byte and adds it to the CRC-16/CCITT-FALSE of the reply. */
static void out_byte(uint8_t byte)
{
	crc ^= (uint16_t)(byte << 8);
	for (unsigned bit = 0; bit < 8u; bit++) {
		crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
	}
	board_tx(byte);
}

static void out_text(const char *s)
{
	while (*s != '\0') {
		out_byte((uint8_t)*s++);
	}
}

static void out_number(uint32_t value)
{
	char digits[10];
	unsigned n = 0;

	do {
		digits[n++] = (char)('0' + value % 10u);
		value /= 10u;
	} while (value != 0u);
	while (n != 0u) {
		out_byte((uint8_t)digits[--n]);
	}
}

static void reply_start(void)
{
	crc = 0xFFFFu;
}

/* Ends the reply with " *" and its CRC as four hexadecimal digits. */
static void reply_end(void)
{
	static const char hex[] = "0123456789ABCDEF";
	uint16_t sum = crc;

	board_tx(' ');
	board_tx('*');
	for (int shift = 12; shift >= 0; shift -= 4) {
		board_tx((uint8_t)hex[(sum >> shift) & 0xFu]);
	}
	board_tx('\n');
}

static void reply(const char *text)
{
	reply_start();
	out_text(text);
	reply_end();
}

static void run(const char *text)
{
	if (same(text, "PING")) {
		reply_start();
		out_text("O ");
		out_number(PROTOCOL);
		out_text(" " BOARD_CHIP " ");
		out_number(TIMER_HZ);
		reply_end();
	} else if (same(text, "PINS")) {
		unsigned pins = board_pins();

		reply_start();
		out_text("P ");
		out_number(pins & 1u);
		out_text(" ");
		out_number(pins >> 1);
		reply_end();
	} else {
		reply("ERR 0 UNKNOWN");
	}
}

static void clear(void)
{
	length = 0;
	too_long = 0;
	damaged = 0;
}

static void store(uint8_t byte)
{
	if (length < REQUEST_MAX) {
		request[length++] = (char)byte;
	} else {
		too_long = 1;
	}
}

static void end_request(void)
{
	request[length] = '\0';
	if (damaged) {
		reply("ERR 0 RX_ERROR");
	} else if (too_long) {
		reply("ERR 0 TOO_LONG");
	} else if (length != 0u) {
		run(request);
	}
	clear();
}

int main(void)
{
	board_init();
	for (;;) {
		uint8_t byte;
		unsigned rx = board_rx(&byte);

		if (rx & BOARD_RX_ERROR) {
			damaged = 1;
		}
		if (!(rx & BOARD_RX_BYTE)) {
			continue;
		}
		if (rx & BOARD_RX_ERROR) {
			store(byte); /* a byte with an error only counts as data */
		} else if (byte == '\n') {
			end_request();
		} else if (byte == CTRL_C) {
			clear();
		} else if (byte != '\r') {
			store(byte);
		}
	}
}
