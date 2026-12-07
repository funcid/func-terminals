#include "emv_apdu.h"

#include "emv_tlv.h"

namespace EmvApdu {

void explainStatus(uint8_t sw1, uint8_t sw2) {
  Serial.print(F("  SW interpretation: "));
  if (sw1 == 0x90 && sw2 == 0x00) Serial.println(F("OK"));
  else if (sw1 == 0x61) Serial.println(F("More data available"));
  else if (sw1 == 0x69 && sw2 == 0x85) Serial.println(F("Conditions not satisfied"));
  else if (sw1 == 0x6A && sw2 == 0x82) Serial.println(F("File not found"));
  else Serial.println(F("See ISO7816/EMV status list"));
}

void logCommand(const char *name, const uint8_t *cmd, uint8_t cmdLen) {
  Serial.println(F("---- CMD ----"));
  Serial.print(F("NAME: "));
  Serial.println(name);
  Serial.print(F("HEX : "));
  EmvTlv::printHex(cmd, cmdLen);
  Serial.println();
  if (cmdLen < 4) return;

  Serial.print(F("  CLA="));
  EmvTlv::printHex(cmd, 1);
  Serial.println();

  Serial.print(F("  INS="));
  EmvTlv::printHex(cmd + 1, 1);
  if (cmd[1] == 0xA4) Serial.print(F(" (SELECT)"));
  if (cmd[1] == 0xA8) Serial.print(F(" (GPO)"));
  if (cmd[1] == 0xB2) Serial.print(F(" (READ RECORD)"));
  Serial.println();

  Serial.print(F("  P1 ="));
  EmvTlv::printHex(cmd + 2, 1);
  Serial.println();
  Serial.print(F("  P2 ="));
  EmvTlv::printHex(cmd + 3, 1);
  Serial.println();

  if (cmdLen >= 5) {
    uint8_t lc = cmd[4];
    Serial.print(F("  Lc ="));
    Serial.println(lc);
    if (cmdLen >= 5 + lc) {
      Serial.print(F("  Data="));
      EmvTlv::printHex(cmd + 5, lc);
      Serial.println();
    }
    if (cmdLen > 5 + lc) {
      Serial.print(F("  Le ="));
      EmvTlv::printHex(cmd + 5 + lc, 1);
      Serial.println();
    }
  }
}

bool exchange(PN532 &nfc, const char *name, uint8_t *cmd, uint8_t cmdLen, uint8_t *rsp,
              uint8_t *rspLen) {
  logCommand(name, cmd, cmdLen);

  if (!nfc.inDataExchange(cmd, cmdLen, rsp, rspLen)) {
    Serial.println(F("---- RSP ----"));
    Serial.println(F("HEX : <exchange failed>"));
    return false;
  }

  Serial.println(F("---- RSP ----"));
  if (*rspLen < 2) return false;

  uint8_t dataLen = *rspLen - 2;
  Serial.print(F("HEX : "));
  EmvTlv::printHex(rsp, *rspLen);
  Serial.println();
  Serial.print(F("DATA LEN: "));
  Serial.println(dataLen);

  if (dataLen) {
    Serial.println(F("DATA TLV:"));
    EmvTlv::dumpTlv(rsp, dataLen, 1);
  }

  Serial.print(F("SW  : "));
  EmvTlv::printHex(rsp + dataLen, 2);
  Serial.println();
  explainStatus(rsp[dataLen], rsp[dataLen + 1]);
  return rsp[dataLen] == 0x90 && rsp[dataLen + 1] == 0x00;
}

}  // namespace EmvApdu
