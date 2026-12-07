#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace EmvTlv {

void printHex(const uint8_t *data, uint8_t len);
void printAscii(const uint8_t *data, uint8_t len);

uint8_t readTag(const uint8_t *p, uint8_t remain, uint16_t *tag, uint8_t *tagLenBytes);
uint8_t readLen(const uint8_t *p, uint8_t remain, uint16_t *len, uint8_t *lenBytes);

bool findTag(const uint8_t *data, uint16_t len, uint16_t want, const uint8_t **val, uint16_t *vlen);
void dumpTlv(const uint8_t *data, uint16_t len, uint8_t depth);
void interpretKnownTag(uint16_t tag, const uint8_t *val, uint16_t len);

uint8_t panBcdToDigits(const uint8_t *bcd, uint16_t len, char *out, uint8_t outMax);
uint8_t track2ToDigits(const uint8_t *track, uint16_t len, char *out, uint8_t outMax);

}  // namespace EmvTlv
