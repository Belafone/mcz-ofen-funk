// Sendesperre der Mess-Firmware: senden nur mit gesetzter UND einmal empfangener eigener Adresse (kein
// Platzhalter), nur mit der am Chip tatsächlich eingestellten Frequenz im 433-MHz-Band, mit Abstand zum Rand.
// Bauen+Laufen: g++ -std=c++17 -Wall -I components/mcz_ofen test/host/sende_test.cpp -o /tmp/st && /tmp/st
#include <cstdio>
#include "mcz_protocol.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FEHLER: " __VA_ARGS__); printf("\n"); } } while (0)
int main() {
  const uint8_t eigene[3] = {0x12, 0x34, 0x56};
  mcz::Packet p; p.b[0] = 0x12; p.b[1] = 0x34; p.b[2] = 0x56; p.b[3] = 0xC4; p.b[4] = 0xB0; mcz::setCrc(p);
  CHECK(mcz::sendeSperre(p, eigene, true, true, 434480000) == nullptr, "eigene Adresse, empfangen, Band ok -> erlaubt");
  CHECK(mcz::sendeSperre(p, eigene, false, true, 434480000) != nullptr, "keine Adresse gesetzt -> gesperrt");
  CHECK(mcz::sendeSperre(p, eigene, true, false, 434480000) != nullptr, "Adresse nie empfangen -> gesperrt");
  mcz::Packet fremd = p; fremd.b[1] = 0x99; mcz::setCrc(fremd);
  CHECK(mcz::sendeSperre(fremd, eigene, true, true, 434480000) != nullptr, "fremde Adresse (Nachbar) -> gesperrt");
  const uint8_t platzhalter[3] = {0xAA, 0xBB, 0xCC};
  mcz::Packet ph = p; ph.b[0] = 0xAA; ph.b[1] = 0xBB; ph.b[2] = 0xCC; mcz::setCrc(ph);
  CHECK(mcz::sendeSperre(ph, platzhalter, true, true, 434480000) != nullptr, "Platzhalter AA BB CC -> gesperrt");
  CHECK(mcz::istPlatzhalter(platzhalter), "AA BB CC ist Platzhalter");
  CHECK(!mcz::istPlatzhalter(eigene), "12 34 56 ist keiner");
  CHECK(mcz::sendeSperre(p, eigene, true, true, 433100000) == nullptr, "433,10 MHz erlaubt");
  CHECK(mcz::sendeSperre(p, eigene, true, true, 434700000) == nullptr, "434,70 MHz erlaubt");
  CHECK(mcz::sendeSperre(p, eigene, true, true, 433050000) != nullptr, "Bandkante 433,05 ohne Abstand -> gesperrt");
  CHECK(mcz::sendeSperre(p, eigene, true, true, 434790000) != nullptr, "Bandkante 434,79 ohne Abstand -> gesperrt");
  CHECK(mcz::sendeSperre(p, eigene, true, true, 868300000) != nullptr, "868 MHz -> gesperrt");
  printf(fails ? "Sendesperre: %d FEHLER\n" : "Sendesperre: alles OK\n", fails);
  return fails ? 1 : 0;
}
