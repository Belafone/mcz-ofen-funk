// Steuerlogik ohne ESPHome-Abhängigkeit (am PC testbar: test/host/logic_test.cpp).
// Regeln (Leitplanken, Timer, Neustart): siehe README.md.
#pragma once
#include "mcz_protocol.h"

namespace mcz {

enum class Mode : uint8_t { AUS = 0, MANUELL = 1, AUTO = 2 };
enum class TimerEvent : uint8_t { KEINS, EIN, AUS };

// Index der Auswahl „Betriebsart“ -> Mode. Unbekannt (z. B. alter Index 3 „Timer“) -> AUS.
inline Mode modeFromIndex(size_t i) { return i <= 2 ? static_cast<Mode>(i) : Mode::AUS; }

constexpr uint8_t MAX_STUFE = 4;     // Leitplanke: Stufe 5 wird nie gesendet
constexpr uint8_t FAN_AUTO = 6;
constexpr float AUTO_HYST = 0.3f;    // ±K um den Sollwert: Stufe bleibt

struct Settings {
  Mode mode = Mode::AUS;
  uint8_t stufe = 2;
  uint8_t l1 = FAN_AUTO, l2 = FAN_AUTO;
  float soll = 21.0f;
};

// MAN-Paket (on) bzw. Modus-Bits 00 (aus). Byte 5 Bit 7 = 1 wie bei Tastendruck.
inline Packet buildPacket(const uint8_t addr[3], bool on, uint8_t stufe, uint8_t l1, uint8_t l2) {
  Packet p;
  memcpy(p.b, addr, 3);
  p.b[3] = (uint8_t)(((l1 & 7) << 5) | ((stufe & 7) << 2) | (on ? 1 : 0));
  p.b[4] = (uint8_t)(0x80 | ((l2 & 7) << 3));
  setCrc(p);
  return p;
}

// „Aus“ immer als bekanntes Originalpaket: aus, Stufe 1, beide Lüfter auto (C4 B0 AD D9).
inline Packet offPacket(const uint8_t addr[3]) { return buildPacket(addr, false, 1, FAN_AUTO, FAN_AUTO); }

// Leitplanken. nullptr = erlaubt, sonst Begründung.
inline const char *checkLimits(const Packet &p) {
  const uint8_t mode = p.b[3] & 3;
  if (mode >= 2) return "nur aus/manuell werden gesendet";
  if (fan(p) > 6 || fan2(p) > 6) return "Lüfterwert ungültig";
  if (mode == 1) {
    if (power(p) < 1 || power(p) > MAX_STUFE) return "Stufe außerhalb 1–4";
    if (fan(p) != FAN_AUTO && fan2(p) != FAN_AUTO) return "mindestens ein Lüfter muss auf auto stehen";
  }
  return nullptr;
}

// Auto-Regler wie die Originalfernbedienung: eine Stufe pro Aufruf (Aufruf alle 60 s), nie aus.
inline uint8_t nextAutoStufe(uint8_t cur, float ist, float soll) {
  if (cur < 1) cur = 1;
  if (cur > MAX_STUFE) cur = MAX_STUFE;
  if (ist < soll - AUTO_HYST && cur < MAX_STUFE) return cur + 1;
  if (ist > soll + AUTO_HYST && cur > 1) return cur - 1;
  return cur;
}

// Timer = Zeitschaltuhr, die Knöpfe drückt: Wurde zwischen zwei Ticks (prev exklusiv, now inklusiv;
// Minuten seit Mitternacht) die Ein- oder Ausschaltzeit überschritten?
// - Sprünge bis 5 min: normal auswerten (der spätere Schaltpunkt gilt).
// - Größere Vorwärtssprünge bis 12 h (Uhrkorrektur, Sommerzeit): verpasstes AUS nachholen, verpasstes
//   EIN nie – ein Ofen soll nicht überraschend zünden. Wurden beide übersprungen, gewinnt AUS
//   (ein großer Sprung ist eine Störung, dann gilt der sichere Zustand).
// - Mehr als 12 h vorwärts = Uhr lief rückwärts (Winterzeit, Korrektur) -> nichts.
// - prev < 0 (erste Uhrzeit nach Neustart) -> nichts; den Neustart selbst sichert MczOfen ab
//   (Betriebsart wird auf Aus gesetzt).
inline TimerEvent timerEvent(int prev, int now, int an, int aus) {
  if (prev < 0 || an == aus) return TimerEvent::KEINS;
  auto fwd = [prev](int t) { return ((t - prev) % 1440 + 1440) % 1440; };   // Minuten vorwärts ab prev
  const int d = fwd(now);
  if (d < 1 || d > 720) return TimerEvent::KEINS;
  const bool e = fwd(an) >= 1 && fwd(an) <= d, a = fwd(aus) >= 1 && fwd(aus) <= d;
  TimerEvent ev = TimerEvent::KEINS;
  if (e && a) ev = fwd(aus) > fwd(an) ? TimerEvent::AUS : TimerEvent::EIN;   // der spätere gilt
  else if (e) ev = TimerEvent::EIN;
  else if (a) ev = TimerEvent::AUS;
  if (d > 5) return a ? TimerEvent::AUS : TimerEvent::KEINS;   // Störung: Aus nachholen, Ein nie
  return ev;
}

// Sendezeit-Budget: Eine Sendung dauert ~0,52 s (Vorträger + 5 Rahmen). Höchstens 300 Sendungen in jeder
// gleitenden Stunde = ~156 s = ~4,3 % Belegung – auch wenn jemand dauernd Einstellungen ändert.
// Normalbetrieb: 6 Wiederholungen/h + 3 je Änderung. Minutengenau gezählt (minute = millis()/60000).
constexpr uint32_t MAX_SENDUNGEN_STUNDE = 300;
struct SendeBudget {
  uint16_t pro_minute[60]{};
  uint32_t letzte{0};
  void vorruecken(uint32_t minute) {
    if (minute < letzte) return;   // Zeit läuft nie rückwärts (Aufrufer zählt überlaufsicher); sonst nichts vergessen
    if (minute - letzte >= 60) { for (auto &x : pro_minute) x = 0; }
    else { for (uint32_t m = letzte + 1; m <= minute; m++) pro_minute[m % 60] = 0; }
    if (minute > letzte) letzte = minute;
  }
  bool erlaubt(uint32_t minute) {
    vorruecken(minute);
    uint32_t summe = 0;
    for (auto x : pro_minute) summe += x;
    return summe < MAX_SENDUNGEN_STUNDE;
  }
  void zaehle(uint32_t minute) { vorruecken(minute); pro_minute[(minute < letzte ? letzte : minute) % 60]++; }
};
// „Aus“ wartet nie auf das Budget – Ausschalten muss immer sofort möglich sein (zählt aber mit).
inline bool brauchtBudget(const Packet &p) { return p.b[3] & 1; }

struct Wunsch {
  bool on;
  uint8_t stufe;
  const char *grund;
};

inline Wunsch wunsch(const Settings &s, uint8_t autoStufe) {
  switch (s.mode) {
    case Mode::MANUELL: return {true, s.stufe, "Manuell"};
    case Mode::AUTO:    return {true, autoStufe, "Auto"};
    case Mode::AUS:     break;
  }
  return {false, 1, "Betriebsart Aus"};
}

}  // namespace mcz
