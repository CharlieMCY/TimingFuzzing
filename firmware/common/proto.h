/* Bench protocol of docs/protocol.md, shared by the observer and target
 * firmware: request lines, numbers and replies with a checksum. The code uses
 * no C library, so it also builds without one.
 */
#ifndef PROTO_H
#define PROTO_H

#include <stdint.h>

#define PROTO_VERSION 1u
#define PROTO_REQUEST_MAX 96u /* bytes before the LF */
#define PROTO_FIELDS_MAX 8u

/* Result flags of one receive poll of the control port. */
#define PROTO_RX_BYTE 1u  /* a byte arrived */
#define PROTO_RX_ERROR 2u /* a receive error occurred: overrun, framing, noise or parity */

struct proto_line {
	char text[PROTO_REQUEST_MAX + 1];
	unsigned length;
	unsigned char too_long; /* more than PROTO_REQUEST_MAX bytes before the LF */
	unsigned char damaged;  /* a receive error occurred since the request began */
	unsigned count;         /* fields of the last request */
	char *field[PROTO_FIELDS_MAX];
};

/* Handles the result of one receive poll: `rx` holds PROTO_RX_* flags and
 * `byte` the received byte. Returns 1 when a request is complete: field[0] to
 * field[count - 1] then hold its fields until the next call. Replies itself to
 * a request that is too long, damaged or malformed. A start in zero state
 * (static storage) needs no initialization.
 */
int proto_feed(struct proto_line *line, unsigned rx, uint8_t byte);

/* 1 if the strings are equal. */
int proto_is(const char *field, const char *word);

enum proto_number {
	PROTO_NUMBER_OK,
	PROTO_NUMBER_RANGE, /* decimal digits, value outside min to max */
	PROTO_NUMBER_FORM,  /* not only decimal digits */
};

/* Reads a decimal number in the range min to max. */
enum proto_number proto_number(const char *field, uint32_t min, uint32_t max, uint32_t *value);

/* Sends one byte on the control port; provided by each firmware. */
void proto_tx(uint8_t byte);

/* A reply is proto_begin(), its fields, then proto_end(), which adds the
 * checksum and the LF.
 */
void proto_begin(void);
void proto_text(const char *text);
void proto_u32(uint32_t value);
void proto_i32(int32_t value);
void proto_end(void);

void proto_reply(const char *text);
void proto_error(uint32_t id, const char *reason); /* ERR id reason */

/* Adds one byte to a CRC-16/CCITT-FALSE; start with 0xFFFF. */
uint16_t proto_crc(uint16_t crc, uint8_t byte);

#endif
