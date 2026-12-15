/* Host build of firmware/common/proto.c for tests/test_firmware_proto.py:
 * collects the reply bytes and the fields of each complete request.
 */
#include <string.h>

#include "proto.h"

static char out[8192];
static size_t out_length;
static struct proto_line line;
static char fields[PROTO_REQUEST_MAX + 1];

void proto_tx(uint8_t byte)
{
	if (out_length < sizeof(out) - 1) {
		out[out_length++] = (char)byte;
	}
}

/* Copies the bytes sent since the last call to dest and returns their count. */
size_t shim_take(char *dest, size_t size)
{
	size_t n = out_length < size ? out_length : size;

	memcpy(dest, out, n);
	out_length = 0;
	return n;
}

/* Calls proto_feed(); after a complete request, fields holds its fields
 * separated by '|'.
 */
int shim_feed(unsigned rx, unsigned byte)
{
	int complete = proto_feed(&line, rx, (uint8_t)byte);

	fields[0] = '\0';
	if (complete) {
		for (unsigned i = 0; i < line.count; i++) {
			if (i != 0u) {
				strcat(fields, "|");
			}
			strcat(fields, line.field[i]);
		}
	}
	return complete;
}

const char *shim_fields(void)
{
	return fields;
}
