// Host-Tests der Steuerlogik. Bauen+Laufen:
// g++ -std=c++17 -Wall -I components/mcz_ofen test/host/logic_test.cpp -o /tmp/logic && /tmp/logic
#include <cstdio>
#include <cstring>
#include "mcz_logic.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FEHLER: " __VA_ARGS__); printf("\n"); } } while (0)
static bool eq(const mcz::Packet &p, const char *hex) {
  mcz::Packet q; for (int i = 0; i < 7; i++) sscanf(hex + 2 * i, "%2hhx", &q.b[i]);
  return memcmp(p.b, q.b, 7) == 0;
}
// Platzhalter-Adresse. Prüfwerte mit tools/testpakete.py erzeugt; mit der echten Adresse sind es
// bitgenau die Pakete aus den Mitschnitten der Originalfernbedienung.
static const uint8_t ADDR_TEST[3] = {0xAA, 0xBB, 0xCC};
int main() {
  using namespace mcz;
  // buildPacket gegen gemessene Originalpakete
  CHECK(eq(buildPacket(ADDR_TEST, true, 1, 6, 5), "AABBCCC5A80DD1"), "MAN 1 auto/5");
  CHECK(eq(buildPacket(ADDR_TEST, true, 2, 6, 6), "AABBCCC9B0DB85"), "MAN 2 auto/auto");
  CHECK(eq(buildPacket(ADDR_TEST, true, 1, 6, 0), "AABBCCC580A8BB"), "MAN 1 auto/aus");
  CHECK(eq(offPacket(ADDR_TEST), "AABBCCC4B0ADD9"), "aus = Originalpaket C4 B0");
  // Leitplanken
  CHECK(checkLimits(buildPacket(ADDR_TEST, true, 4, 6, 6)) == nullptr, "Stufe 4 erlaubt");
  CHECK(checkLimits(buildPacket(ADDR_TEST, true, 5, 6, 6)) != nullptr, "Stufe 5 gesperrt");
  CHECK(checkLimits(buildPacket(ADDR_TEST, true, 2, 3, 3)) != nullptr, "kein Lüfter auto gesperrt");
  CHECK(checkLimits(buildPacket(ADDR_TEST, true, 2, 6, 3)) == nullptr, "ein Lüfter auto reicht");
  CHECK(checkLimits(offPacket(ADDR_TEST)) == nullptr, "aus erlaubt");
  Packet eco = buildPacket(ADDR_TEST, true, 2, 6, 6); eco.b[3] |= 3; setCrc(eco);
  CHECK(checkLimits(eco) != nullptr, "ECO gesperrt");
  // Auto-Regler: eine Stufe pro Schritt, 1..4, Hysterese 0,3 K
  CHECK(nextAutoStufe(3, 19.0f, 21.0f) == 4, "zu kalt -> hoch");
  CHECK(nextAutoStufe(4, 19.0f, 21.0f) == 4, "nie über 4");
  CHECK(nextAutoStufe(2, 23.0f, 21.0f) == 1, "zu warm -> runter");
  CHECK(nextAutoStufe(1, 25.0f, 21.0f) == 1, "nie unter 1 (nie aus)");
  CHECK(nextAutoStufe(3, 21.2f, 21.0f) == 3, "in Hysterese bleibt");
  CHECK(nextAutoStufe(3, 20.8f, 21.0f) == 3, "in Hysterese bleibt (unten)");
  CHECK(nextAutoStufe(9, 21.0f, 21.0f) == 4, "Eingang wird begrenzt");
  // Wunschzustand (Timer ist keine Betriebsart mehr, sondern drückt nur die Knöpfe)
  Settings s; s.stufe = 2;
  s.mode = Mode::AUS;     CHECK(!wunsch(s, 3).on, "Aus");
  s.mode = Mode::MANUELL; Wunsch w = wunsch(s, 3); CHECK(w.on && w.stufe == 2, "Manuell");
  s.mode = Mode::AUTO;    w = wunsch(s, 3); CHECK(w.on && w.stufe == 3, "Auto nimmt Reglerstufe");
  CHECK(modeFromIndex(0) == Mode::AUS && modeFromIndex(2) == Mode::AUTO, "Index -> Betriebsart");
  CHECK(modeFromIndex(3) == Mode::AUS, "alter Index 3 (Timer) -> Aus, nie raten");
  // Timer-Schaltpunkte: Minuten seit Mitternacht, prev = letzter Tick, now = aktueller Tick
  const int EIN = 4 * 60 + 30, AUS = 10 * 60 + 30;
  CHECK(timerEvent(EIN - 1, EIN, EIN, AUS) == TimerEvent::EIN, "04:29 -> 04:30 schaltet ein");
  CHECK(timerEvent(EIN, EIN, EIN, AUS) == TimerEvent::KEINS, "gleiche Minute: nur einmal");
  CHECK(timerEvent(EIN, EIN + 1, EIN, AUS) == TimerEvent::KEINS, "nach dem Schaltpunkt nichts mehr");
  CHECK(timerEvent(AUS - 1, AUS, EIN, AUS) == TimerEvent::AUS, "10:29 -> 10:30 schaltet aus");
  CHECK(timerEvent(EIN - 2, EIN + 1, EIN, AUS) == TimerEvent::EIN, "kleiner Sprung (3 min) trifft trotzdem");
  CHECK(timerEvent(-1, EIN, EIN, AUS) == TimerEvent::KEINS, "erste Uhrzeit nach Start: nichts nachholen");
  CHECK(timerEvent(-1, 0, 0, 6 * 60) == TimerEvent::KEINS, "Start genau um 00:00 mit Ein 00:00: nichts nachholen");
  CHECK(timerEvent(EIN - 30, EIN + 30, EIN, AUS) == TimerEvent::KEINS, "Uhr springt 1 h: nichts nachholen");
  CHECK(timerEvent(EIN + 1, EIN - 1, EIN, AUS) == TimerEvent::KEINS, "Uhr läuft rückwärts: nichts");
  CHECK(timerEvent(EIN - 1, EIN, EIN, EIN) == TimerEvent::KEINS, "Ein = Aus: Timer tut nichts");
  CHECK(timerEvent(23 * 60 + 59, 0, 0, 6 * 60) == TimerEvent::EIN, "Mitternacht 00:00 schaltet ein");
  CHECK(timerEvent(23 * 60 + 58, 1, 0, 6 * 60) == TimerEvent::EIN, "über Mitternacht gesprungen");
  CHECK(timerEvent(22 * 60 - 1, 22 * 60, 22 * 60, 2 * 60) == TimerEvent::EIN, "Fenster über Mitternacht: ein");
  CHECK(timerEvent(2 * 60 - 1, 2 * 60, 22 * 60, 2 * 60) == TimerEvent::AUS, "Fenster über Mitternacht: aus");
  CHECK(timerEvent(EIN - 1, EIN + 2, EIN, EIN + 1) == TimerEvent::AUS, "beide überschritten: der spätere gilt");
  // Gutachten Astra 09.12. (#7): verpasstes AUS wird nachgeholt, verpasstes EIN nie (nicht überraschend zünden)
  CHECK(timerEvent(AUS - 30, AUS + 30, EIN, AUS) == TimerEvent::AUS, "Uhr springt 1 h über Aus: Aus nachholen");
  CHECK(timerEvent(AUS - 6, AUS + 1, EIN, AUS) == TimerEvent::AUS, "Sprung 7 min über Aus: Aus nachholen");
  CHECK(timerEvent(EIN - 6, EIN + 1, EIN, AUS) == TimerEvent::KEINS, "Sprung 7 min über Ein: nichts");
  CHECK(timerEvent(EIN - 10, EIN + 10, EIN, EIN + 5) == TimerEvent::AUS, "großer Sprung über Ein und später Aus: Aus");
  CHECK(timerEvent(EIN - 10, EIN + 10, EIN + 5, EIN) == TimerEvent::AUS, "großer Sprung über Aus und später Ein: Aus gewinnt (Störung = sicher)");
  CHECK(timerEvent(2 * 60, 3 * 60, 20 * 60, 2 * 60 + 30) == TimerEvent::AUS, "Sommerzeit 02:00->03:00 über Aus 02:30: Aus");
  CHECK(timerEvent(3 * 60, 2 * 60, 20 * 60, 2 * 60 + 30) == TimerEvent::KEINS, "Winterzeit 03:00->02:00: nichts");
  CHECK(timerEvent(AUS + 1, AUS - 1, EIN, AUS) == TimerEvent::KEINS, "Uhr 2 min rückwärts über Aus: nichts");
  // Sendezeit-Budget: höchstens MAX_SENDUNGEN_STUNDE Sendungen in jeder gleitenden Stunde
  {
    SendeBudget b;
    for (uint32_t k = 0; k < MAX_SENDUNGEN_STUNDE; k++) { CHECK(b.erlaubt(5), "Sendung %u erlaubt", k); b.zaehle(5); }
    CHECK(!b.erlaubt(5), "Budget erschöpft -> gesperrt");
    CHECK(!b.erlaubt(64), "nach 59 min noch gesperrt");
    CHECK(b.erlaubt(65), "nach 60 min wieder frei");
    SendeBudget c;
    for (uint32_t m = 0; m < 600; m++) { CHECK(c.erlaubt(m), "Dauerbetrieb Minute %u", m); c.zaehle(m); }
    CHECK(c.erlaubt(100000), "großer Zeitsprung: alles frei");
    SendeBudget d;
    for (uint32_t k = 0; k < MAX_SENDUNGEN_STUNDE; k++) d.zaehle(500);
    CHECK(!d.erlaubt(10), "Minute läuft rückwärts: Budget bleibt gesperrt (nicht alles vergessen)");
    CHECK(!d.erlaubt(559), "danach weiter gesperrt bis eine Stunde um ist");
    CHECK(d.erlaubt(560), "nach einer Stunde frei");
  }
  {
    Packet aus = offPacket(ADDR_TEST), an = buildPacket(ADDR_TEST, true, 2, 6, 6);
    CHECK(!brauchtBudget(aus), "Aus wartet nie auf das Sendebudget");
    CHECK(brauchtBudget(an), "Ein/Ändern zählt aufs Budget");
  }
  printf("%s\n", fails ? "FEHLER" : "Logik: alles OK");
  return fails ? 1 : 0;
}
