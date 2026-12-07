#pragma once

#include <PN532.h>
#include <stdint.h>

namespace EmvApdu {

void explainStatus(uint8_t sw1, uint8_t sw2);
void logCommand(const char *name, const uint8_t *cmd, uint8_t cmdLen);

// Returns true when SW=9000. rspLen is in/out (buffer size / received length).
bool exchange(PN532 &nfc, const char *name, uint8_t *cmd, uint8_t cmdLen, uint8_t *rsp,
              uint8_t *rspLen);

}  // namespace EmvApdu
