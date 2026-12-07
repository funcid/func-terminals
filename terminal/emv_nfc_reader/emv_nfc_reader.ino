/*
 * EMV NFC lab reader — Arduino Uno + PN532 (SPI, Seeed stack)
 *
 * Flow: PPSE -> SELECT AID -> GPO -> READ RECORD (AFL)
 * Full APDU/TLV dump including PAN/Track2 (lab only, not PCI).
 *
 * Libs: Seeed-Studio PN532 (PN532_SPI + PN532)
 * Critical: readPassiveTargetID(..., inlist=true) — without inlist, inDataExchange fails.
 *
 * Switches: SET0=L, SET1=H (SPI)
 * Wiring: VCC->5V, GND->GND, SCK->D13, MISO(M)->D12, MOSI(MO)->D11, NSS->D10
 */

#include <SPI.h>
#include <PN532_SPI.h>
#include <PN532.h>

#include "config.h"
#include "emv_session.h"
#include "emv_tlv.h"

PN532_SPI pn532spi(SPI, kPn532SsPin);
PN532 nfc(pn532spi);
static uint8_t gRsp[kRspBufSize];

void setup() {
  Serial.begin(kSerialBaud);
  while (!Serial && millis() < 2000) {
  }

  Serial.println();
  Serial.println(F("=== EMV NFC lab reader (SPI/Seeed) ==="));
  Serial.println(F("Full APDU/TLV dump — lab only"));

  nfc.begin();
  uint32_t version = nfc.getFirmwareVersion();
  if (!version) {
    Serial.println(F("PN532 not found"));
    while (true) delay(1000);
  }

  Serial.print(F("PN532 FW "));
  Serial.print((version >> 16) & 0xFF);
  Serial.print('.');
  Serial.println((version >> 8) & 0xFF);

  nfc.SAMConfig();
  nfc.setPassiveActivationRetries(0x02);
  Serial.println(F("Ready / field on"));
}

void loop() {
  static unsigned long lastHb = 0;
  if (millis() - lastHb >= kHeartbeatMs) {
    lastHb = millis();
    Serial.println(F("[hb] waiting card"));
  }

  uint8_t uid[7];
  uint8_t uidLen = 0;
  // inlist=true is mandatory for subsequent inDataExchange (EMV APDU).
  if (!nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, kCardPollTimeoutMs, true)) {
    return;
  }

  EmvSession::runCardSession(nfc, gRsp, sizeof(gRsp), uid, uidLen);
  delay(kSessionCooldownMs);
}
