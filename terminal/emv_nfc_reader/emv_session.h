#pragma once

#include <PN532.h>
#include <stdint.h>

namespace EmvSession {

bool extractFirstAid(const uint8_t *data, uint8_t len, uint8_t *aidOut, uint8_t *aidLenOut);
uint8_t buildPdolData(const uint8_t *pdol, uint16_t pdolLen, uint8_t *out, uint8_t outMax);
void logPanFromRecord(const uint8_t *data, uint16_t len);
bool runGpoAndRecords(PN532 &nfc, uint8_t *rspBuf, uint8_t rspBufSize, const uint8_t *fci,
                      uint8_t fciLen);
bool runCardSession(PN532 &nfc, uint8_t *rspBuf, uint8_t rspBufSize, const uint8_t *uid,
                    uint8_t uidLen);

}  // namespace EmvSession
