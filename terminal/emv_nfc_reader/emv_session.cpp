#include "emv_session.h"

#include <string.h>

#include "config.h"
#include "emv_apdu.h"
#include "emv_tlv.h"

namespace EmvSession {

bool extractFirstAid(const uint8_t *data, uint8_t len, uint8_t *aidOut, uint8_t *aidLenOut) {
  const uint8_t *val = nullptr;
  uint16_t vlen = 0;
  if (!EmvTlv::findTag(data, len, 0x4F, &val, &vlen) || vlen == 0 || vlen > kAidMax) return false;
  memcpy(aidOut, val, vlen);
  *aidLenOut = (uint8_t)vlen;
  return true;
}

uint8_t buildPdolData(const uint8_t *pdol, uint16_t pdolLen, uint8_t *out, uint8_t outMax) {
  uint16_t off = 0;
  uint8_t outLen = 0;
  while (off < pdolLen) {
    uint16_t tag = 0;
    uint8_t tagBytes = 0;
    if (!EmvTlv::readTag(pdol + off, pdolLen - off, &tag, &tagBytes)) break;
    off += tagBytes;
    if (off >= pdolLen) break;
    uint8_t tl = pdol[off++];

    if ((uint16_t)outLen + tl > outMax) return 0;
    memset(out + outLen, 0x00, tl);

    if (tag == 0x9F7A && tl >= 1) {
      out[outLen] = 0x00;
    } else if (tag == 0x5F2A && tl >= 2) {
      out[outLen] = 0x06;
      out[outLen + 1] = 0x43;  // RUB
    } else if (tag == 0x9F02 && tl >= 6) {
      out[outLen + 4] = 0x01;
      out[outLen + 5] = 0x00;  // 1.00
    } else if (tag == 0x9F35 && tl >= 1) {
      out[outLen] = 0x22;
    } else if (tag == 0x9F40 && tl >= 5) {
      out[outLen] = 0x60;
      out[outLen + 1] = 0x00;
      out[outLen + 2] = 0xF0;
      out[outLen + 3] = 0xA0;
      out[outLen + 4] = 0x01;
    }
    outLen += tl;
  }
  return outLen;
}

void logPanFromRecord(const uint8_t *data, uint16_t len) {
  const uint8_t *val = nullptr;
  uint16_t vlen = 0;
  char digits[24];

  if (EmvTlv::findTag(data, len, 0x5A, &val, &vlen)) {
    uint8_t n = EmvTlv::panBcdToDigits(val, vlen, digits, sizeof(digits));
    Serial.print(F("PAN: "));
    Serial.println(digits);
    Serial.print(F("PAN length: "));
    Serial.println(n);
    return;
  }

  if (EmvTlv::findTag(data, len, 0x57, &val, &vlen)) {
    uint8_t n = EmvTlv::track2ToDigits(val, vlen, digits, sizeof(digits));
    Serial.print(F("Track2 VAL: "));
    EmvTlv::printHex(val, (uint8_t)vlen);
    Serial.println();
    Serial.print(F("PAN: "));
    Serial.println(digits);
    Serial.print(F("PAN length: "));
    Serial.println(n);
  }
}

bool runGpoAndRecords(PN532 &nfc, uint8_t *rspBuf, uint8_t rspBufSize, const uint8_t *fci,
                      uint8_t fciLen) {
  const uint8_t *pdol = nullptr;
  uint16_t pdolLen = 0;
  uint8_t pdolData[kPdolDataMax];
  uint8_t pdolDataLen = 0;

  if (EmvTlv::findTag(fci, fciLen, 0x9F38, &pdol, &pdolLen)) {
    Serial.print(F("PDOL found, len="));
    Serial.println(pdolLen);
    pdolDataLen = buildPdolData(pdol, pdolLen, pdolData, sizeof(pdolData));
  } else {
    Serial.println(F("No PDOL, sending empty GPO data object"));
  }

  uint8_t cmd[48];
  uint8_t idx = 0;
  cmd[idx++] = 0x80;
  cmd[idx++] = 0xA8;
  cmd[idx++] = 0x00;
  cmd[idx++] = 0x00;
  uint8_t lcIndex = idx++;
  cmd[idx++] = 0x83;
  cmd[idx++] = pdolDataLen;
  for (uint8_t i = 0; i < pdolDataLen; i++) cmd[idx++] = pdolData[i];
  cmd[lcIndex] = (uint8_t)(idx - lcIndex - 1);
  cmd[idx++] = 0x00;

  uint8_t rspLen = rspBufSize;
  if (!EmvApdu::exchange(nfc, "GPO", cmd, idx, rspBuf, &rspLen) || rspLen < 2) {
    Serial.println(F("GPO failed"));
    return false;
  }

  uint8_t bodyLen = rspLen - 2;
  const uint8_t *afl = nullptr;
  uint16_t aflLen = 0;

  if (!EmvTlv::findTag(rspBuf, bodyLen, 0x94, &afl, &aflLen)) {
    if (bodyLen >= 3 && rspBuf[0] == 0x80) {
      uint8_t rawLen = rspBuf[1];
      if (rawLen >= 2 && (uint16_t)(2 + rawLen) <= bodyLen) {
        afl = rspBuf + 4;
        aflLen = rawLen - 2;
      }
    }
  }

  if (!afl || aflLen < 4) {
    Serial.println(F("AFL not found/too short"));
    logPanFromRecord(rspBuf, bodyLen);
    return false;
  }

  Serial.print(F("AFL entries: "));
  Serial.println(aflLen / 4);

  bool panFound = false;
  for (uint16_t i = 0; i + 3 < aflLen; i += 4) {
    uint8_t sfi = afl[i] >> 3;
    uint8_t firstRec = afl[i + 1];
    uint8_t lastRec = afl[i + 2];
    Serial.print(F("AFL SFI="));
    Serial.print(sfi);
    Serial.print(F(" records "));
    Serial.print(firstRec);
    Serial.print('-');
    Serial.println(lastRec);

    for (uint8_t rec = firstRec; rec <= lastRec; rec++) {
      uint8_t rr[5] = {0x00, 0xB2, rec, (uint8_t)((sfi << 3) | 0x04), 0x00};
      rspLen = rspBufSize;
      if (!EmvApdu::exchange(nfc, "READ RECORD", rr, sizeof(rr), rspBuf, &rspLen) || rspLen < 2) {
        continue;
      }
      logPanFromRecord(rspBuf, rspLen - 2);

      const uint8_t *val = nullptr;
      uint16_t vlen = 0;
      if (EmvTlv::findTag(rspBuf, rspLen - 2, 0x5A, &val, &vlen) ||
          EmvTlv::findTag(rspBuf, rspLen - 2, 0x57, &val, &vlen)) {
        panFound = true;
      }
    }
  }

  if (!panFound) {
    Serial.println(F("PAN: <not found in readable records>"));
  }
  return panFound;
}

bool runCardSession(PN532 &nfc, uint8_t *rspBuf, uint8_t rspBufSize, const uint8_t *uid,
                    uint8_t uidLen) {
  Serial.println();
  Serial.println(F("================ CARD SESSION ================"));
  Serial.print(F("UID HEX: "));
  EmvTlv::printHex(uid, uidLen);
  Serial.println();

  uint8_t selectPpse[] = {0x00, 0xA4, 0x04, 0x00, 0x0E, 0x32, 0x50, 0x41, 0x59, 0x2E,
                          0x53, 0x59, 0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31, 0x00};
  uint8_t rspLen = rspBufSize;
  if (!EmvApdu::exchange(nfc, "SELECT PPSE", selectPpse, sizeof(selectPpse), rspBuf, &rspLen) ||
      rspLen < 2) {
    Serial.println(F("SESSION RESULT: PPSE failed"));
    Serial.println(F("============================================"));
    return false;
  }

  uint8_t aid[kAidMax];
  uint8_t aidLen = 0;
  if (!extractFirstAid(rspBuf, rspLen - 2, aid, &aidLen)) {
    Serial.println(F("No AID in PPSE"));
    Serial.println(F("============================================"));
    return false;
  }

  uint8_t selectAid[24];
  uint8_t idx = 0;
  selectAid[idx++] = 0x00;
  selectAid[idx++] = 0xA4;
  selectAid[idx++] = 0x04;
  selectAid[idx++] = 0x00;
  selectAid[idx++] = aidLen;
  memcpy(selectAid + idx, aid, aidLen);
  idx += aidLen;
  selectAid[idx++] = 0x00;

  rspLen = rspBufSize;
  if (!EmvApdu::exchange(nfc, "SELECT AID", selectAid, idx, rspBuf, &rspLen) || rspLen < 2) {
    Serial.println(F("SESSION RESULT: SELECT AID failed"));
    Serial.println(F("============================================"));
    return false;
  }

  static uint8_t fci[kFciBufSize];
  uint8_t fciLen = rspLen - 2;
  if (fciLen > sizeof(fci)) fciLen = sizeof(fci);
  memcpy(fci, rspBuf, fciLen);

  bool ok = runGpoAndRecords(nfc, rspBuf, rspBufSize, fci, fciLen);
  Serial.println(ok ? F("SESSION RESULT: debug + pan complete") : F("SESSION RESULT: debug complete (no pan)"));
  Serial.println(F("============================================"));
  return ok;
}

}  // namespace EmvSession
