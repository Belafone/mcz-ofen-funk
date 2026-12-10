// Prüft den SENDER, ohne zu senden:
//  1) encodeFrame erzeugt für ein aufgenommenes Paket bitgenau die Folge,
//     die wir von der Originalfernbedienung mitgeschnitten haben.
//  2) Für alle bekannten Pakete: decodeFrame(encodeFrame(p)) == p.
//  3) Die Feld-Setter ändern nur ihr Feld und rechnen die CRC neu.
// Bauen+Laufen: g++ -std=c++17 -Wall -I components/mcz_ofen test/host/encode_test.cpp -o /tmp/enc && /tmp/enc
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
#include "mcz_protocol.h"

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FEHLER: " __VA_ARGS__); printf("\n"); } } while (0)

static mcz::Packet pk(const char *hex) {
  mcz::Packet p;
  for (int i = 0; i < 7; i++) sscanf(hex + 2 * i, "%2hhx", &p.b[i]);
  return p;
}

int main() {
  // 1) Funkfolge für Paket AA BB CC 05 98 2D D6, erzeugt mit tools/testpakete.py (unabhängig vom
  //    C++-Encoder). Am 09.12.2026 bestätigt: Mit der echten Adresse liefert das Werkzeug bitgenau
  //    einen Mitschnitt der Originalfernbedienung. Die letzten 2 Zeichen (LL) fehlen wie im Mitschnitt,
  //    weil sie in der Pause aufgehen.
  const std::string captured =
      "HHHLHLLHHLLHHLLHHLLHHLHLHLLHHHLHLLHHLHLHLLHHLHLLHLHHLLHHHLHLHLLHLHHLHLLHLHLHLHHLLHHHLLHLHLHLHLHHLLHHLLHLHHLLHHHLHLLHLHHLHLLHLHLHLHHLHLLHHHLLHLHHLLHHLHLLHHLLHLHHLLHHHLHLHLLHHLLHHLHLLHLHHLH";
  char buf[256];
  int n = mcz::encodeFrame(pk("AABBCC05982DD6"), buf, sizeof(buf));
  CHECK(n == 189, "Rahmenlänge %d statt 189", n);
  CHECK(std::string(buf, n - 2) == captured, "Sendefolge weicht vom Mitschnitt ab");
  CHECK(buf[n - 1] == 'L' && buf[n - 2] == 'L', "Rahmen endet nicht mit LL");

  // 2) Rundreise für alle bisher gemessenen Pakete
  const char *known[] = {"AABBCCC5983B82", "AABBCCD59838F1", "AABBCC05982DD6", "AABBCCC5B09EE8",
                         "AABBCCD5B09D9B", "AABBCCCEB04212", "AABBCCCCB02470", "AABBCC659826FC",
                         "AABBCCC4B0ADD9", "AABBCCC6305A33", "AABBCCC9B0DB85", "AABBCCCDB01741",
                         "AABBCCD1B0515F", "AABBCCA5B095C2", "AABBCC85B09324", "AABBCC65B08396",
                         "AABBCC45B08570", "AABBCC25B08E5A", "AABBCC05B088BC"};
  int ok = 0;
  for (const char *h : known) {
    std::string hex(h);
    hex.erase(std::remove(hex.begin(), hex.end(), ' '), hex.end());
    mcz::Packet p = pk(hex.c_str()), q;
    CHECK(mcz::crcOk(p), "CRC des Mitschnitts %s falsch", hex.c_str());
    n = mcz::encodeFrame(p, buf, sizeof(buf));
    CHECK(mcz::decodeFrame(buf, n, q) && memcmp(p.b, q.b, 7) == 0, "Rundreise %s", hex.c_str());
    ok++;
  }

  // 3) Setter gegen gemessene Pakete: aus C5 B0 (auto, Stufe 1, an) ...
  mcz::Packet p = pk("AABBCCC5B09EE8");
  mcz::Packet a = p; mcz::setFan(a, 2);
  CHECK(memcmp(a.b, pk("AABBCC45B08570").b, 7) == 0, "setFan(2) != gemessenes 45 B0 85 70");
  a = p; mcz::setFan(a, 0);
  CHECK(memcmp(a.b, pk("AABBCC05B088BC").b, 7) == 0, "setFan(0) != gemessenes 05 B0 88 BC");
  a = p; mcz::setOn(a, false);
  CHECK(memcmp(a.b, pk("AABBCCC4B0ADD9").b, 7) == 0, "setOn(false) != gemessenes C4 B0 AD D9");
  a = pk("AABBCCC5983B82"); mcz::setPower(a, 5);
  CHECK(memcmp(a.b, pk("AABBCCD59838F1").b, 7) == 0, "setPower(5) != gemessenes D5 98 38 F1");

  // 4) Ganze Sendung (Träger + 5 Rahmen) durch den DEKODER schicken:
  //    muss 5 von 5 Rahmen erkennen und genau das Paket liefern.
  {
    mcz::Packet base = pk("AABBCCC6305A33"), tx = base, got;
    mcz::setFan2(tx, 5); mcz::setKeyFlag(tx, true);
    CHECK(mcz::fan2(tx) == 5 && mcz::fan(tx) == mcz::fan(base) && mcz::power(tx) == mcz::power(base)
          && (tx.b[3] & 3) == (base.b[3] & 3), "setFan2 ändert andere Felder");
    CHECK(tx.b[4] == 0xA8, "Byte 5 = %02X statt A8 (gemessen: Lüfter 2 = 5 mit Tastendruck)", tx.b[4]);
    static int32_t tl[2048];
    int m = mcz::buildTransmission(tx, tl, 2048);
    int frames = 0;
    int hits = mcz::decodeCapture(tl, m, got, frames);
    CHECK(hits == 5 && frames == 5 && memcmp(got.b, tx.b, 7) == 0,
          "Sendung nicht dekodierbar: %d/%d Rahmen", hits, frames);
    printf("Sendung: %d Pulse, Dekoder %d/%d Rahmen, Paket ", m, hits, frames);
    for (int i = 0; i < 7; i++) printf("%02X ", got.b[i]);
    printf("\n");
  }

  printf("%d Pakete Rundreise, %s\n", ok, fails ? "FEHLER" : "alles OK");
  return fails ? 1 : 0;
}
