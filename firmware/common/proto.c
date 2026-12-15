/* Bench protocol of docs/protocol.md: see proto.h. */
#include "proto.h"

#define CTRL_C 0x03u

static void clear(struct proto_line *line)
{
	line->length = 0;
	line->too_long = 0;
	line->damaged = 0;
}

/* Splits the request at single spaces. Returns 0 if a field is empty, a byte
 * is not printable ASCII, or there are more than PROTO_FIELDS_MAX fields.
 */
static int split(struct proto_line *line)
{
	unsigned count = 0;
	char *start = line->text;

	for (unsigned i = 0; i <= line->length; i++) {
		char *c = &line->text[i];

		if (i == line->length || *c == ' ') {
			if (c == start || count == PROTO_FIELDS_MAX) {
				return 0;
			}
			line->field[count++] = start;
			*c = '\0';
			start = c + 1;
		} else if (*c < '!' || *c > '~') {
			return 0;
		}
	}
	line->count = count;
	return 1;
}

static int end_request(struct proto_line *line)
{
	int complete = 0;

	if (line->damaged) {
		proto_error(0, "RX_ERROR");
	} else if (line->too_long) {
		proto_error(0, "TOO_LONG");
	} else if (line->length != 0u) {
		complete = split(line);
		if (!complete) {
			proto_error(0, "UNKNOWN");
		}
	}
	clear(line); /* the fields stay readable until the next byte */
	return complete;
}

int proto_feed(struct proto_line *line, unsigned rx, uint8_t byte)
{
	if (rx & PROTO_RX_ERROR) {
		line->damaged = 1;
	}
	if (!(rx & PROTO_RX_BYTE)) {
		return 0;
	}
	if (!(rx & PROTO_RX_ERROR)) { /* a byte with an error only counts as data */
		if (byte == '\n') {
			return end_request(line);
		}
		if (byte == CTRL_C) {
			clear(line);
			return 0;
		}
		if (byte == '\r') {
			return 0;
		}
	}
	if (line->length < PROTO_REQUEST_MAX) {
		line->text[line->length++] = (char)byte;
	} else {
		line->too_long = 1;
	}
	return 0;
}

int proto_is(const char *field, const char *word)
{
	while (*field != '\0' && *field == *word) {
		field++;
		word++;
	}
	return *field == *word;
}

enum proto_number proto_number(const char *field, uint32_t min, uint32_t max, uint32_t *value)
{
	uint32_t sum = 0;
	int over = 0;

	if (*field == '\0') {
		return PROTO_NUMBER_FORM;
	}
	for (; *field != '\0'; field++) {
		if (*field < '0' || *field > '9') {
			return PROTO_NUMBER_FORM;
		}
		uint32_t digit = (uint32_t)(*field - '0');

		if (sum > (UINT32_MAX - digit) / 10u) {
			over = 1;
		} else {
			sum = sum * 10u + digit;
		}
	}
	if (over || sum < min || sum > max) {
		return PROTO_NUMBER_RANGE;
	}
	*value = sum;
	return PROTO_NUMBER_OK;
}

uint16_t proto_crc(uint16_t crc, uint8_t byte)
{
	crc ^= (uint16_t)(byte << 8);
	for (unsigned bit = 0; bit < 8u; bit++) {
		crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
	}
	return crc;
}

static uint16_t reply_crc;

static void out(uint8_t byte)
{
	reply_crc = proto_crc(reply_crc, byte);
	proto_tx(byte);
}

void proto_begin(void)
{
	reply_crc = 0xFFFFu;
}

void proto_text(const char *text)
{
	while (*text != '\0') {
		out((uint8_t)*text++);
	}
}

void proto_u32(uint32_t value)
{
	char digits[10];
	unsigned n = 0;

	do {
		digits[n++] = (char)('0' + value % 10u);
		value /= 10u;
	} while (value != 0u);
	while (n != 0u) {
		out((uint8_t)digits[--n]);
	}
}

void proto_i32(int32_t value)
{
	if (value < 0) {
		out('-');
		proto_u32(0u - (uint32_t)value);
	} else {
		proto_u32((uint32_t)value);
	}
}

/* Ends the reply with " *", its CRC as four hexadecimal digits, and LF. */
void proto_end(void)
{
	static const char hex[] = "0123456789ABCDEF";

	proto_tx(' ');
	proto_tx('*');
	for (int shift = 12; shift >= 0; shift -= 4) {
		proto_tx((uint8_t)hex[(reply_crc >> shift) & 0xFu]);
	}
	proto_tx('\n');
}

void proto_reply(const char *text)
{
	proto_begin();
	proto_text(text);
	proto_end();
}

void proto_error(uint32_t id, const char *reason)
{
	proto_begin();
	proto_text("ERR ");
	proto_u32(id);
	proto_text(" ");
	proto_text(reason);
	proto_end();
}
