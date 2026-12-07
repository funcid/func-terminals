#include "emv_tlv.h"

namespace EmvTlv {

void printHex(const uint8_t *data, uint8_t len) {
  for (uint8_t i = 0; i < len; i++) {
    if (data[i] < 0x10) Serial.print('0');
    Serial.print(data[i], HEX);
    if (i + 1 < len) Serial.print(' ');
  }
}

void printAscii(const uint8_t *data, uint8_t len) {
  for (uint8_t i = 0; i < len; i++) {
    char c = (char)data[i];
    Serial.print((c >= 32 && c <= 126) ? c : '.');
  }
}

uint8_t readTag(const uint8_t *p, uint8_t remain, uint16_t *tag, uint8_t *tagLenBytes) {
  if (remain == 0) return 0;
  *tagLenBytes = 1;
  *tag = p[0];
  if ((p[0] & 0x1F) == 0x1F) {
    if (remain < 2) return 0;
    *tag = ((uint16_t)p[0] << 8) | p[1];
    *tagLenBytes = 2;
  }
  return 1;
}

uint8_t readLen(const uint8_t *p, uint8_t remain, uint16_t *len, uint8_t *lenBytes) {
  if (remain == 0) return 0;
  if (p[0] & 0x80) {
    uint8_t n = p[0] & 0x7F;
    if (n == 0 || n > 2 || remain < (uint8_t)(1 + n)) return 0;
    *len = 0;
    for (uint8_t i = 0; i < n; i++) *len = (*len << 8) | p[1 + i];
    *lenBytes = 1 + n;
  } else {
    *len = p[0];
    *lenBytes = 1;
  }
  return 1;
}

void interpretKnownTag(uint16_t tag, const uint8_t *val, uint16_t len) {
  Serial.print(F("    meaning: "));
  switch (tag) {
    case 0x6F:
      Serial.println(F("FCI Template"));
      break;
    case 0x70:
      Serial.println(F("Record Template"));
      break;
    case 0x77:
      Serial.println(F("Response Message Template Format 2"));
      break;
    case 0x80:
      Serial.println(F("Response Message Template Format 1"));
      break;
    case 0x82:
      Serial.println(F("AIP"));
      break;
    case 0x94:
      Serial.println(F("AFL"));
      break;
    case 0x84:
      Serial.print(F("DF Name="));
      printAscii(val, (uint8_t)len);
      Serial.println();
      break;
    case 0xA5:
      Serial.println(F("FCI Proprietary Template"));
      break;
    case 0xBF0C:
      Serial.println(F("FCI Issuer Discretionary Data"));
      break;
    case 0x61:
      Serial.println(F("Application Template"));
      break;
    case 0x4F:
      Serial.print(F("AID="));
      printHex(val, (uint8_t)len);
      Serial.println();
      break;
    case 0x50:
      Serial.print(F("Label="));
      printAscii(val, (uint8_t)len);
      Serial.println();
      break;
    case 0x87:
      Serial.print(F("Priority="));
      if (len) Serial.println(val[0], HEX);
      else Serial.println('-');
      break;
    case 0x9F38:
      Serial.println(F("PDOL"));
      break;
    case 0x5F2D:
      Serial.print(F("Lang="));
      printAscii(val, (uint8_t)len);
      Serial.println();
      break;
    case 0x5A:
      Serial.println(F("PAN (tag 5A)"));
      break;
    case 0x57:
      Serial.println(F("Track2 Equivalent (tag 57)"));
      break;
    case 0x5F34:
      Serial.println(F("PAN Sequence Number"));
      break;
    default:
      Serial.println(F("EMV tag"));
      break;
  }
}

void dumpTlv(const uint8_t *data, uint16_t len, uint8_t depth) {
  uint16_t off = 0;
  while (off < len) {
    uint16_t tag = 0;
    uint8_t tagBytes = 0;
    if (!readTag(data + off, len - off, &tag, &tagBytes)) break;
    off += tagBytes;

    uint16_t vlen = 0;
    uint8_t lenBytes = 0;
    if (!readLen(data + off, len - off, &vlen, &lenBytes)) break;
    off += lenBytes;
    if (off + vlen > len) break;

    for (uint8_t d = 0; d < depth; d++) Serial.print(F("  "));
    Serial.print(F("TAG "));
    Serial.print(tag, HEX);
    Serial.print(F(" LEN "));
    Serial.print(vlen);
    Serial.print(F(" VAL "));
    printHex(data + off, (uint8_t)((vlen > 24) ? 24 : vlen));
    if (vlen > 24) Serial.print(F(" ..."));
    Serial.println();
    interpretKnownTag(tag, data + off, vlen);

    uint8_t first = (tag > 0xFF) ? (uint8_t)(tag >> 8) : (uint8_t)tag;
    if (first & 0x20) {
      dumpTlv(data + off, vlen, depth + 1);
    }
    off += vlen;
  }
}

bool findTag(const uint8_t *data, uint16_t len, uint16_t want, const uint8_t **val, uint16_t *vlen) {
  uint16_t off = 0;
  while (off < len) {
    uint16_t tag = 0;
    uint8_t tagBytes = 0;
    if (!readTag(data + off, len - off, &tag, &tagBytes)) return false;
    off += tagBytes;

    uint16_t l = 0;
    uint8_t lb = 0;
    if (!readLen(data + off, len - off, &l, &lb)) return false;
    off += lb;
    if (off + l > len) return false;

    if (tag == want) {
      *val = data + off;
      *vlen = l;
      return true;
    }

    uint8_t first = (tag > 0xFF) ? (uint8_t)(tag >> 8) : (uint8_t)tag;
    if (first & 0x20) {
      if (findTag(data + off, l, want, val, vlen)) return true;
    }
    off += l;
  }
  return false;
}

uint8_t panBcdToDigits(const uint8_t *bcd, uint16_t len, char *out, uint8_t outMax) {
  uint8_t n = 0;
  for (uint16_t i = 0; i < len && n + 1 < outMax; i++) {
    uint8_t hi = bcd[i] >> 4;
    uint8_t lo = bcd[i] & 0x0F;
    if (hi > 9) break;
    out[n++] = (char)('0' + hi);
    if (lo == 0x0F) break;
    if (lo > 9) break;
    if (n + 1 >= outMax) break;
    out[n++] = (char)('0' + lo);
  }
  out[n] = 0;
  return n;
}

uint8_t track2ToDigits(const uint8_t *track, uint16_t len, char *out, uint8_t outMax) {
  uint8_t n = 0;
  for (uint16_t i = 0; i < len && n + 1 < outMax; i++) {
    uint8_t hi = track[i] >> 4;
    uint8_t lo = track[i] & 0x0F;
    if (hi == 0x0D) break;
    if (hi <= 9) out[n++] = (char)('0' + hi);
    if (lo == 0x0D) break;
    if (lo == 0x0F) break;
    if (lo <= 9 && n + 1 < outMax) out[n++] = (char)('0' + lo);
  }
  out[n] = 0;
  return n;
}

}  // namespace EmvTlv
