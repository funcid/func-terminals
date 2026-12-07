#pragma once

#include <stdint.h>

// Lab EMV NFC reader — not PCI / not production.
// SPI + Seeed PN532 stack (inlist=true required for inDataExchange / EMV APDU).

constexpr uint8_t kPn532SsPin = 10;

constexpr uint32_t kSerialBaud = 115200;
constexpr uint16_t kRspBufSize = 96;
constexpr uint8_t kPdolDataMax = 32;
constexpr uint8_t kFciBufSize = 96;
constexpr uint8_t kAidMax = 16;

constexpr unsigned long kHeartbeatMs = 800;
constexpr unsigned long kSessionCooldownMs = 1500;
constexpr uint16_t kCardPollTimeoutMs = 200;
