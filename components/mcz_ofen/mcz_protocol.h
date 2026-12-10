// =============================================================================
// MCZ-Funkprotokoll – aus eigenen Mitschnitten ABGELEITET (20.11.2026)
// =============================================================================
// Nichts davon stammt vom Hersteller. Gemessenes Format:
//   - Frequenz ~434,48 MHz, OOK (Sender an/aus)
//   - Grundeinheit T = 421 µs, Manchester-Kodierung (ein Bit = 2 T, H->L = 1)
//   - Ein Rahmen = 7 Blöcke; jeder Block beginnt mit 3 T HIGH (Sync – in
//     Manchester unmöglich, daher eindeutig), dann 1 T LOW, dann 11 Bit:
//     8 Datenbits (höchstes zuerst) + Kennbit + Parität (gerade, über 9 Bit)
//     + Stoppbit. Kennbit = 1 nur im ersten Block.
//   - Byte 6+7 = CRC-16/XMODEM über Byte 1–5 (passte auf 8/8 Pakete)
//   - Pro Tastendruck ~100 ms Dauerträger, dann 5 gleiche Rahmen, 4,6 ms Pause
//
// Reines C++ ohne Arduino – kompiliert auch auf dem PC (test/host/).
// =============================================================================
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace mcz {

constexpr uint32_t T_US = 421;

struct Packet { uint8_t b[7]; };

inline uint16_t crc16xmodem(const uint8_t *d, size_t n) {
  uint16_t c = 0x0000;
  for (size_t i = 0; i < n; i++) {
    c ^= (uint16_t)d[i] << 8;
    for (int k = 0; k < 8; k++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
  }
  return c;
}

inline bool crcOk(const Packet &p) {
  return crc16xmodem(p.b, 5) == (uint16_t)(p.b[5] << 8 | p.b[6]);
}

// sym = Folge aus 'H'/'L', ein Zeichen pro T. true, wenn genau 7 Blöcke mit
// gültigem Manchester und gültiger Parität gefunden wurden.
inline bool decodeFrame(const char *sym, int len, Packet &p) {
  auto findSync = [&](int from) {
    for (int k = from; k + 2 < len; k++)
      if (sym[k] == 'H' && sym[k + 1] == 'H' && sym[k + 2] == 'H') return k;
    return -1;
  };
  int blocks = 0;
  int s = findSync(0);
  while (s >= 0 && blocks < 7) {
    const int start = s + 3;
    const int next = findSync(start);
    const int end = next < 0 ? len : next;
    uint16_t bits = 0;
    int nb = 0;
    for (int k = start + 1; k + 1 < end && nb < 11; k += 2) {
      if (sym[k] == sym[k + 1]) return false;          // kein gültiges Manchester-Bit
      bits = (uint16_t)((bits << 1) | (sym[k] == 'H' ? 1 : 0));
      nb++;
    }
    if (nb < 10) return false;
    if (nb == 10) bits = (uint16_t)((bits << 1) | 1);  // letztes Stoppbit fehlt am Rahmenende
    const uint8_t data = (uint8_t)(bits >> 3);
    const uint8_t flag = (bits >> 2) & 1;
    const uint8_t par  = (bits >> 1) & 1;
    if (((__builtin_popcount(data) + flag) & 1) != par) return false;
    p.b[blocks++] = data;
    s = next;
  }
  return blocks == 7;
}

// Zerlegt einen Mitschnitt (+µs HIGH / -µs LOW) in Rahmen und dekodiert jeden.
// VERÄNDERT v. Rückgabe: wie viele Rahmen das häufigste gültige Paket zeigten
// (0 = nichts dekodierbar); framesTotal = Anzahl erkannter Rahmen.
inline int decodeCapture(int32_t *v, uint32_t n, Packet &best, int &framesTotal) {
  // 1) Störspitzen (<150 µs) dem Vorgänger zuschlagen, gleiche Pegel verbinden
  uint32_t m = 0;
  for (uint32_t i = 0; i < n; i++) {
    const int32_t d = v[i];
    if (m > 0 && (abs(d) < 150 || (d > 0) == (v[m - 1] > 0))) {
      v[m - 1] = (v[m - 1] > 0 ? 1 : -1) * (abs(v[m - 1]) + abs(d));
    } else {
      v[m++] = d;
    }
  }
  // 2) Rahmen sammeln (Grenze: LOW > 2 ms oder Puls > 5 ms) und dekodieren
  static char sym[512];
  Packet found[8];
  int nFound = 0, len = 0;
  framesTotal = 0;
  for (uint32_t i = 0; i <= m; i++) {
    const bool boundary = (i == m) || v[i] < -2000 || abs(v[i]) > 5000;
    if (boundary) {
      if (len >= 180) {
        framesTotal++;
        Packet p;
        if (decodeFrame(sym, len, p) && crcOk(p) && nFound < 8) found[nFound++] = p;
      }
      len = 0;
      continue;
    }
    uint32_t units = ((uint32_t)abs(v[i]) + T_US / 2) / T_US;
    if (units < 1) units = 1;
    for (uint32_t u = 0; u < units && len < (int)sizeof(sym); u++) sym[len++] = v[i] > 0 ? 'H' : 'L';
  }
  // 3) häufigstes Paket bestimmen
  int bestCount = 0;
  for (int a = 0; a < nFound; a++) {
    int c = 0;
    for (int b = 0; b < nFound; b++) c += memcmp(found[a].b, found[b].b, 7) == 0;
    if (c > bestCount) { bestCount = c; best = found[a]; }
  }
  return bestCount;
}

// =============================================================================
// Senden (Phase 4): Paket -> H/L-Folge, exakt wie bei der Originalfernbedienung
// =============================================================================

// Byte 6+7 (Prüfsumme) aus Byte 1–5 neu berechnen.
inline void setCrc(Packet &p) {
  const uint16_t c = crc16xmodem(p.b, 5);
  p.b[5] = (uint8_t)(c >> 8);
  p.b[6] = (uint8_t)(c & 0xFF);
}

// Feldzugriffe auf Byte 4 (alles gemessen, siehe docs/protokoll.md)
inline uint8_t fan(const Packet &p)   { return p.b[3] >> 5; }          // 0 aus, 1–5, 6 auto
inline uint8_t power(const Packet &p) { return (p.b[3] >> 2) & 0x07; } // 1–5
inline bool    isOn(const Packet &p)  { return p.b[3] & 0x01; }
inline void setFan(Packet &p, uint8_t v)   { p.b[3] = (uint8_t)((p.b[3] & 0x1F) | ((v & 7) << 5)); setCrc(p); }
inline void setPower(Packet &p, uint8_t v) { p.b[3] = (uint8_t)((p.b[3] & 0xE3) | ((v & 7) << 2)); setCrc(p); }
inline void setOn(Packet &p, bool on)      { p.b[3] = (uint8_t)((p.b[3] & 0xFE) | (on ? 1 : 0)); setCrc(p); }

// Ein Rahmen als Zeichenfolge, ein Zeichen pro T. Jeder Block:
//   HHH (Sync) + L + 11 Manchester-Bits (H->L = 1) + L
// Die beiden L am Rahmenende verschmelzen beim Senden mit der Pause.
// Rückgabe: Länge (7 × 27 = 189).
inline int encodeFrame(const Packet &p, char *out, int max) {
  int n = 0;
  auto put = [&](char c) { if (n < max) out[n++] = c; };
  for (int i = 0; i < 7; i++) {
    const uint8_t data = p.b[i];
    const uint8_t flag = (i == 0) ? 1 : 0;
    const uint8_t par  = (uint8_t)((__builtin_popcount(data) + flag) & 1);
    const uint16_t bits = (uint16_t)((data << 3) | (flag << 2) | (par << 1) | 1);  // Stoppbit 1
    put('H'); put('H'); put('H'); put('L');
    for (int k = 10; k >= 0; k--) {
      if ((bits >> k) & 1) { put('H'); put('L'); } else { put('L'); put('H'); }
    }
    put('L');
  }
  return n;
}

// Zeitplan der Sendung (gemessen an der Originalfernbedienung):
constexpr uint32_t TX_CARRIER_US = 99000;  // Dauerträger vorab (gemessen 97–99 ms)
constexpr uint32_t TX_GAP_US     = 4600;   // LOW zwischen zwei Rahmen (gemessen 4596–4605 µs)
constexpr int      TX_FRAMES     = 5;

inline uint8_t fan2(const Packet &p) { return (p.b[4] >> 3) & 0x07; }
inline void setFan2(Packet &p, uint8_t v) { p.b[4] = (uint8_t)((p.b[4] & 0xC7) | ((v & 7) << 3)); setCrc(p); }
// Byte 5 Bit 7: bei Tastendrücken der Fernbedienung immer 1 (Hypothese: Piep).
inline void setKeyFlag(Packet &p, bool v) { p.b[4] = (uint8_t)((p.b[4] & 0x7F) | (v ? 0x80 : 0)); setCrc(p); }

// Gesamte Sendung als Pulsliste (+µs HIGH / -µs LOW) – dasselbe Format wie
// ein Mitschnitt. Dadurch kann der Dekoder die Sendung am PC prüfen.
// Ablauf wie gemessen: Dauerträger, 1 T LOW, 5 Rahmen mit 4,6 ms Pause.
inline int buildTransmission(const Packet &p, int32_t *out, int max) {
  int n = 0;
  auto push = [&](bool high, uint32_t us) {
    const int32_t v = high ? (int32_t)us : -(int32_t)us;
    if (n > 0 && ((out[n - 1] > 0) == high)) out[n - 1] += v;   // gleicher Pegel -> verlängern
    else if (n < max) out[n++] = v;
  };
  char sym[200];
  const int len = encodeFrame(p, sym, sizeof(sym));
  push(true, TX_CARRIER_US);
  push(false, T_US);
  for (int f = 0; f < TX_FRAMES; f++) {
    for (int i = 0; i < len; i++) push(sym[i] == 'H', T_US);
    if (f < TX_FRAMES - 1) push(false, TX_GAP_US - 2 * T_US);    // Rahmen endet schon mit 2 T LOW
  }
  return n;
}

// Platzhalter aus Doku und Beispielen – nie als echte Adresse benutzen.
inline bool istPlatzhalter(const uint8_t a[3]) {
  return (a[0] == 0xAA && a[1] == 0xBB && a[2] == 0xCC) || (a[0] == 0 && a[1] == 0 && a[2] == 0) ||
         (a[0] == 0xFF && a[1] == 0xFF && a[2] == 0xFF);
}

// Mess-Firmware: Senden nur mit ausdrücklich gesetzter eigener Adresse, die seit dem Setzen auch einmal
// von der eigenen Fernbedienung empfangen wurde (Gegenprobe), und nur mit der am Chip tatsächlich
// eingestellten Frequenz im 433-MHz-Band für Funkanwendungen geringer Reichweite (433,05–434,79 MHz),
// mit Abstand zum Rand für Quarztoleranz und Signalbreite. Liefert den Sperrgrund oder nullptr.
constexpr uint32_t BAND_MIN_HZ = 433100000UL, BAND_MAX_HZ = 434700000UL;
inline const char *sendeSperre(const Packet &p, const uint8_t eigene[3], bool gesetzt, bool empfangen,
                               uint32_t chipFreqHz) {
  if (!gesetzt) return "keine eigene Adresse gesetzt (Befehl: addr XX XX XX)";
  if (istPlatzhalter(eigene)) return "Platzhalter-Adresse – die Adresse der eigenen Fernbedienung setzen";
  if (!empfangen) return "Adresse noch nicht von der eigenen Fernbedienung empfangen – dort einmal etwas ändern";
  if (p.b[0] != eigene[0] || p.b[1] != eigene[1] || p.b[2] != eigene[2]) return "Paket hat fremde Adresse";
  if (chipFreqHz < BAND_MIN_HZ || chipFreqHz > BAND_MAX_HZ) return "Frequenz außerhalb 433,10–434,70 MHz";
  return nullptr;
}

}  // namespace mcz
