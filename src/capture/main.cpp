// =============================================================================
// Phase 2 – Mitschneiden der Original-Fernbedienung
// =============================================================================
// Der CC1101 läuft im "asynchronen Direktmodus": Er demoduliert das Funksignal
// und gibt das Ergebnis als rohe 0/1-Folge an GDO0 (D1) aus – ohne selbst
// Pakete, Präambel oder Prüfsummen zu erwarten. Der ESP misst per Interrupt
// die Zeit zwischen zwei Flanken. So entsteht eine Liste von Pulslängen:
//     +412 = 412 µs HIGH (Sender an),   -388 = 388 µs LOW (Sender aus)
//
// Problem dabei: Ohne Signal dreht der Empfänger seine Verstärkung hoch und
// GDO0 zappelt im Rauschen. Deshalb wird nur ausgegeben, wenn die Empfangs-
// stärke (RSSI) deutlich über dem gemessenen Rauschboden liegt ("Trigger").
//
// SENDEN: nur per Befehl "send …" (Phase 4), immer genau EINE Sendung, nie automatisch.
//
// Über das MCZ-Protokoll wird nichts angenommen. Die Startfrequenz 433,92 MHz
// ist dein Vorgabewert. MCZ-Handbücher anderer Modelle nennen 434,5 MHz –
// darum gibt es den Befehl "scan", der die echte Frequenz MISST.
// =============================================================================

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <RadioLib.h>
#include <mcz_protocol.h>

// ---- Pins (NodeMCU-Beschriftung -> GPIO) ------------------------------------
constexpr uint8_t PIN_CSN  = 15;  // D8
constexpr uint8_t PIN_GDO0 = 5;   // D1 – asynchroner Datenausgang
constexpr uint8_t PIN_GDO2 = 4;   // D2 – hier unbenutzt
// SCK=D5, MISO=D6, MOSI=D7: Hardware-SPI, nimmt RadioLib automatisch.

CC1101 radio = new Module(PIN_CSN, PIN_GDO0, RADIOLIB_NC, PIN_GDO2);

// ---- Einstellungen (alle per Serial-Befehl änderbar, siehe "help") ----------
// Achtung RadioLib 8: Die Kommentare in der Bibliothek sagen "MHz"/"kHz",
// gerechnet wird aber in Hz. Deshalb steht hier überall Hz.
struct Settings {
  uint32_t freqHz   = 434480000;  // Trägerfrequenz – per "scan" GEMESSEN am 20.11.
                                  // (Spitze 434,45–434,50 MHz, −28 dBm)
  bool     ook      = true;       // true = ASK/OOK, false = 2-FSK
  uint32_t rxBwHz   = 325000;     // Empfangsbandbreite (58–812 kHz)
  uint32_t bitRate  = 20000;      // Datenrate in Baud. Startwert, nicht gemessen:
                                  // im Async-Modus nur indirekt wirksam. Bei
                                  // verwaschenen Pulsen probeweise erhöhen.
  uint32_t fskDevHz = 20000;      // Frequenzhub, nur bei FSK
  float    trigDb   = 15.0f;      // Trigger: so viele dB über dem Rauschboden (12 gab 1 Fehlauslöser)
  float    trigAbs  = -60.0f;     // feste Schwelle in dBm (NAN = relativ). Fest, weil der
                                  // Rauschboden binnen 1 h von −81 auf −98 dBm fiel und der
                                  // relative Trigger dann auf Fremdfunk ansprang (gemessen)
  uint16_t gapMs    = 100;        // so lange unter Schwelle = Mitschnitt fertig
} cfg;

// =============================================================================
// Pulspuffer (Ringpuffer) – wird vom Interrupt gefüllt
// =============================================================================
// Ringpuffer: ein Array, in das immer weiter geschrieben wird; am Ende geht es
// vorne weiter. "head" zählt ALLE je geschriebenen Einträge, die Position im
// Array ist head % BUF_N. So sieht man auch, ob alte Daten überschrieben wurden.
constexpr uint32_t BUF_N = 4096;               // Zweierpotenz -> schnelles %
volatile int32_t  pulseBuf[BUF_N];             // +µs = HIGH, -µs = LOW
volatile uint32_t head = 0;
volatile uint32_t lastEdgeUs = 0;

// IRAM_ATTR: Interrupt-Code muss im schnellen RAM liegen, nicht im Flash –
// sonst stürzt der ESP8266 ab, wenn der Interrupt während eines Flash-
// Zugriffs kommt.
void IRAM_ATTR onEdge() {
  const uint32_t now = micros();
  const uint32_t dur = now - lastEdgeUs;
  lastEdgeUs = now;
  // GPIP liest den Pin direkt aus dem Register (schneller als digitalRead).
  // Der Pegel JETZT ist der neue; die gemessene Dauer gehört zum alten Pegel.
  const bool levelNow = GPIP(PIN_GDO0);
  const int32_t d = dur > 0x7FFFFFFFUL ? 0x7FFFFFFF : (int32_t)dur;
  pulseBuf[head & (BUF_N - 1)] = levelNow ? -d : d;
  head = head + 1;
}

void captureOn() {
  lastEdgeUs = micros();
  attachInterrupt(digitalPinToInterrupt(PIN_GDO0), onEdge, CHANGE);
}
void captureOff() { detachInterrupt(digitalPinToInterrupt(PIN_GDO0)); }

// =============================================================================
// Funk-Hilfsfunktionen
// =============================================================================

// RSSI = Received Signal Strength Indicator, Empfangsstärke in dBm.
// -100 dBm = praktisch nichts, -40 dBm = Fernbedienung direkt daneben.
// Formel aus dem TI-Datenblatt (Abschnitt 17.3): Rohwert ist ein vorzeichen-
// behaftetes Byte in halben dB, Offset 74 dB für 433 MHz.
// (RadioLibs getRSSI() rundet im Direktmodus auf ganze dB – daher selbst.)
float readRssi() {
  const uint8_t raw = radio.SPIreadRegister(RADIOLIB_CC1101_REG_RSSI);
  const int16_t s = raw >= 128 ? (int16_t)raw - 256 : raw;
  return s / 2.0f - 74.0f;
}

// Schreibt alle Einstellungen in den Chip und startet den Empfang.
bool applyRadio() {
  captureOff();
  int16_t st = radio.standby();
  if (st == RADIOLIB_ERR_NONE) st = radio.setFrequency(cfg.freqHz);
  if (st == RADIOLIB_ERR_NONE) st = radio.setOOK(cfg.ook);
  if (st == RADIOLIB_ERR_NONE) st = radio.setBitRate(cfg.bitRate);
  if (st == RADIOLIB_ERR_NONE) st = radio.setRxBandwidth(cfg.rxBwHz);
  if (st == RADIOLIB_ERR_NONE && !cfg.ook) st = radio.setFrequencyDeviation(cfg.fskDevHz);
  if (st == RADIOLIB_ERR_NONE) st = radio.receiveDirectAsync();
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("FEHLER beim Einstellen des Funkchips: RadioLib-Code %d\n", st);
    return false;
  }
  captureOn();
  return true;
}

// =============================================================================
// Rauschboden und Trigger
// =============================================================================
float noiseFloor = -100.0f;   // laufender Mittelwert, wenn KEIN Signal da ist

float threshold() {
  return isnan(cfg.trigAbs) ? noiseFloor + cfg.trigDb : cfg.trigAbs;
}

// Misst den Rauschboden frisch (500 ms Mittelwert). Während der Messung
// bitte KEINE Taste drücken.
void measureNoise() {
  float sum = 0;
  for (int i = 0; i < 250; i++) { sum += readRssi(); delay(2); }
  noiseFloor = sum / 250.0f;
}

// =============================================================================
// Auswertungshilfe: häufigste Pulslängen
// =============================================================================
// Fasst ähnliche Längen (±25 %) zu Gruppen zusammen. Das ist nur eine
// Lesehilfe für Phase 3 – die Rohliste darüber ist die eigentliche Messung.
struct Cluster { uint32_t sum; uint32_t n; };

void printClusters(const char *label, const int32_t *v, uint32_t n, bool high) {
  Cluster c[10] = {};
  uint8_t used = 0;
  uint32_t other = 0;
  for (uint32_t i = 0; i < n; i++) {
    if ((v[i] > 0) != high) continue;
    const uint32_t d = high ? v[i] : -v[i];
    bool placed = false;
    for (uint8_t k = 0; k < used; k++) {
      const uint32_t mean = c[k].sum / c[k].n;
      if (d * 4 >= mean * 3 && d * 4 <= mean * 5) { c[k].sum += d; c[k].n++; placed = true; break; }
    }
    if (!placed) {
      if (used < 10) { c[used].sum = d; c[used].n = 1; used++; } else other++;
    }
  }
  // nach Häufigkeit sortieren (einfaches Einfügesortieren, max. 10 Einträge)
  for (uint8_t i = 1; i < used; i++)
    for (uint8_t j = i; j > 0 && c[j].n > c[j - 1].n; j--) { Cluster t = c[j]; c[j] = c[j - 1]; c[j - 1] = t; }
  Serial.printf("  %s:", label);
  for (uint8_t k = 0; k < used && k < 6; k++) Serial.printf("  ~%lu µs (%lux)", (unsigned long)(c[k].sum / c[k].n), (unsigned long)c[k].n);
  if (other) Serial.printf("  +%lu sonstige", (unsigned long)other);
  Serial.println();
}

// =============================================================================
// Dekoder (Phase 3) – Format und Herleitung siehe components/mcz_ofen/mcz_protocol.h
// =============================================================================
using mcz::Packet;
using mcz::decodeCapture;
bool rawAlways = false;       // Befehl "raw": Rohdaten immer mit ausgeben

// Letztes gültiges Paket der Originalfernbedienung = VORLAGE fürs Senden.
// So stimmen alle Felder, die wir nicht ändern wollen, mit dem Ofenzustand überein.
Packet lastRx;
bool haveLastRx = false;
int8_t txPowerDbm = -10;      // Sendeleistung: Start niedrig, Obergrenze 0 dBm (Sollbruchstelle)
uint32_t lastTxMs = 0;

// LEITPLANKEN (Phase 4, vorläufig – werden in Phase 5 Teil der Konfiguration)
constexpr uint8_t MAX_STUFE = 4;                         // Stufe 5 wird nie gesendet
uint8_t txAddr[3] = {0, 0, 0};   // eigene Funkadresse, per "addr XX XX XX" – ohne sie wird nie gesendet
bool haveTxAddr = false;
bool txAddrEmpfangen = false;   // Gegenprobe: eigene Fernbedienung seit dem Setzen einmal gehört

// =============================================================================
// Mitschnitt ausgeben
// =============================================================================
static int32_t snap[BUF_N];   // Kopie des Puffers, damit der Interrupt nicht reinschreibt
uint32_t captureNo = 0;
uint32_t captureStartMs = 0;   // Zeitpunkt (ms seit Start), an dem der Trigger auslöste

void dumpCapture(uint32_t from, uint32_t to, float peak, float avg, uint32_t durMs, bool overflow);

// Dekodiert den Mitschnitt; Rohdaten nur, wenn das Format nicht passt (oder
// "raw" an ist). Der Interrupt bleibt bis zum Schluss aus, damit pulseBuf
// unverändert bleibt – dumpCapture kopiert daraus noch einmal frisch.
void reportCapture(uint32_t from, uint32_t to, float peak, float avg, uint32_t durMs, bool overflow) {
  captureOff();
  uint32_t n = to - from;
  if (n > BUF_N) { from = to - BUF_N; n = BUF_N; overflow = true; }
  for (uint32_t i = 0; i < n; i++) snap[i] = pulseBuf[(from + i) & (BUF_N - 1)];
  Packet p;
  int frames = 0;
  const int hits = decodeCapture(snap, n, p, frames);   // verändert snap (ok)
  captureNo++;
  if (hits > 0) {
    Serial.printf("t=%8lu ms  PAKET #%lu  ", (unsigned long)captureStartMs, (unsigned long)captureNo);
    for (int i = 0; i < 7; i++) Serial.printf("%02X ", p.b[i]);
    Serial.printf(" CRC ok  (%d von %d Rahmen gleich)  RSSI max %.1f dBm\n", hits, frames, peak);
    lastRx = p;                 // neue Vorlage fürs Senden
    haveLastRx = true;
    if (haveTxAddr && memcmp(p.b, txAddr, 3) == 0) txAddrEmpfangen = true;
    if (rawAlways) dumpCapture(from, to, peak, avg, durMs, overflow);   // schaltet selbst wieder ein
    else captureOn();
    return;
  }
  Serial.printf("t=%8lu ms  MITSCHNITT #%lu passt NICHT zum bekannten Format (%d Rahmen, RSSI max %.1f dBm, %lu ms) – Rohdaten:\n",
                (unsigned long)captureStartMs, (unsigned long)captureNo, frames, peak, (unsigned long)durMs);
  dumpCapture(from, to, peak, avg, durMs, overflow);
}

void dumpCapture(uint32_t from, uint32_t to, float peak, float avg, uint32_t durMs, bool overflow) {
  captureOff();                // während der Ausgabe nicht mitschneiden
  uint32_t n = to - from;
  if (n > BUF_N) { from = to - BUF_N; n = BUF_N; overflow = true; }
  for (uint32_t i = 0; i < n; i++) snap[i] = pulseBuf[(from + i) & (BUF_N - 1)];

  Serial.println();
  Serial.printf("=== MITSCHNITT #%lu  f=%.3f MHz  %s  BW=%lu kHz  RSSI max %.1f / mittel %.1f dBm"
                "  Rauschen %.1f dBm  Flanken %lu  Dauer %lu ms\n",
                (unsigned long)captureNo, cfg.freqHz / 1e6, cfg.ook ? "OOK" : "FSK",
                (unsigned long)(cfg.rxBwHz / 1000), peak, avg, noiseFloor,
                (unsigned long)n, (unsigned long)durMs);
  if (overflow) Serial.println(F("  ACHTUNG: Puffer voll – Anfang fehlt. Taste kürzer drücken."));
  // Rohliste, 16 Werte pro Zeile. Der erste Wert ist meist Rauschen VOR dem
  // Signal (Vorlauf), der letzte die Pause danach.
  for (uint32_t i = 0; i < n; i++) {
    Serial.printf("%+ld", (long)snap[i]);
    Serial.print((i % 16 == 15 || i == n - 1) ? '\n' : ' ');
  }
  Serial.println(F("--- Häufigste Längen (Lesehilfe, ±25 % zusammengefasst):"));
  printClusters("HIGH", snap, n, true);
  printClusters("LOW ", snap, n, false);
  Serial.printf("=== ENDE #%lu\n", (unsigned long)captureNo);
  captureOn();
}

// =============================================================================
// Frequenz-Scan: Wo funkt die Fernbedienung wirklich?
// =============================================================================
// Springt schrittweise über einen Frequenzbereich und merkt sich pro Schritt
// die HÖCHSTE gemessene Empfangsstärke ("Spitzenwert halten"). Während des
// Scans die Taste gedrückt halten oder immer wieder drücken.
void runScan(float fromMHz, float toMHz, uint32_t stepKHz, uint32_t seconds) {
  const uint32_t steps = (uint32_t)((toMHz - fromMHz) * 1000.0f / stepKHz) + 1;
  if (steps < 2 || steps > 200) { Serial.println(F("Scan: 2–200 Schritte erlaubt.")); return; }
  static float peak[200];
  for (uint32_t i = 0; i < steps; i++) peak[i] = -200;

  captureOff();
  const uint32_t savedBw = cfg.rxBwHz;
  radio.setRxBandwidth(stepKHz * 2000UL);   // Fenster etwas breiter als Schritt -> keine Lücken
  Serial.printf("SCAN %.3f–%.3f MHz, Schritt %lu kHz, %lu s. JETZT Taste drücken/halten ...\n",
                fromMHz, toMHz, (unsigned long)stepKHz, (unsigned long)seconds);
  const uint32_t end = millis() + seconds * 1000UL;
  uint32_t sweeps = 0;
  while ((int32_t)(millis() - end) < 0) {
    for (uint32_t i = 0; i < steps; i++) {
      radio.setFrequency((uint32_t)(fromMHz * 1e6f) + i * stepKHz * 1000UL);
      radio.SPIsendCommand(RADIOLIB_CC1101_CMD_RX);  // Empfang neu starten (kalibriert dabei)
      delayMicroseconds(1200);                       // Kalibrierung + RSSI einschwingen lassen
      for (int r = 0; r < 3; r++) {
        const float v = readRssi();
        if (v > peak[i]) peak[i] = v;
        delayMicroseconds(150);
      }
      yield();  // ESP8266-Watchdog füttern
    }
    sweeps++;
  }

  // Ergebnis: Balken pro Frequenz, höchster Wert markiert
  uint32_t best = 0;
  for (uint32_t i = 1; i < steps; i++) if (peak[i] > peak[best]) best = i;
  Serial.printf("SCAN fertig: %lu Durchläufe. Spitzenwert je Frequenz:\n", (unsigned long)sweeps);
  for (uint32_t i = 0; i < steps; i++) {
    const float f = fromMHz + i * stepKHz / 1000.0f;
    int bars = (int)((peak[i] + 110.0f) / 2.0f);   // -110 dBm = 0 Striche, 2 dB pro Strich
    if (bars < 0) bars = 0;
    if (bars > 40) bars = 40;
    Serial.printf("  %8.3f MHz %6.1f dBm |", f, peak[i]);
    for (int b = 0; b < bars; b++) Serial.print('#');
    Serial.println(i == best ? "  <== Maximum" : "");
  }
  Serial.printf("Stärkstes Signal bei %.3f MHz (%.1f dBm). Übernehmen mit:  f %.3f\n",
                fromMHz + best * stepKHz / 1000.0f, peak[best], fromMHz + best * stepKHz / 1000.0f);
  Serial.println(F("Hinweis: Liegt das Maximum kaum über den Nachbarn, war wohl keine Taste aktiv."));

  cfg.rxBwHz = savedBw;
  applyRadio();
}

// =============================================================================
// Serial-Befehle
// =============================================================================
void printStatus() {
  Serial.printf("Frequenz %.3f MHz | Modulation %s | Bandbreite %lu kHz | Datenrate %lu Bd",
                cfg.freqHz / 1e6, cfg.ook ? "ASK/OOK" : "2-FSK",
                (unsigned long)(cfg.rxBwHz / 1000), (unsigned long)cfg.bitRate);
  if (!cfg.ook) Serial.printf(" | Hub %lu kHz", (unsigned long)(cfg.fskDevHz / 1000));
  Serial.println();
  Serial.printf("Rauschboden %.1f dBm | Trigger %.1f dBm (%s) | Ende nach %u ms Stille\n",
                noiseFloor, threshold(), isnan(cfg.trigAbs) ? "Rauschen+dB" : "fest", cfg.gapMs);
}

void printHelp() {
  Serial.println(F(
    "Befehle (Enter zum Abschicken):\n"
    "  help                 diese Hilfe\n"
    "  status               aktuelle Einstellungen\n"
    "  f 434.5              Frequenz in MHz\n"
    "  m ook | m fsk        Modulation umschalten\n"
    "  dev 20               FSK-Frequenzhub in kHz\n"
    "  bw 325               Empfangsbandbreite in kHz (58–812)\n"
    "  br 20000             Datenrate in Baud\n"
    "  t 12                 Trigger: 12 dB über Rauschboden\n"
    "  t -70                Trigger: feste Schwelle -70 dBm (Zahl < 0)\n"
    "  gap 100              Mitschnitt endet nach 100 ms Stille\n"
    "  noise                Rauschboden neu messen (keine Taste drücken!)\n"
    "  raw                  Rohdaten bei jedem Paket an/aus\n"
    "  addr XX XX XX        eigene Funkadresse setzen (ohne sie sendet nichts)\n"
    "  send vorlage         zeigt das letzte Paket der Fernbedienung\n"
    "  send l2 5            EINMAL senden: Vorlage mit Lüfter 2 = 5 (l1/l2 0-6, stufe 1-5, aus)\n"
    "  send zustand man 1 6 5   Paket komplett bauen: Modus, Stufe, Lüfter 1, Lüfter 2 (6 = auto)\n"
    "  pwr -10              Sendeleistung (-30/-20/-15/-10/0 dBm)\n"
    "  rssi                 Empfangsstärke 10 s lang live anzeigen\n"
    "  scan                 Frequenzsuche 433,0–435,5 MHz, 50 kHz, 10 s\n"
    "  scan 433.5 435 25 15 dasselbe mit Start, Ende, Schritt kHz, Sekunden\n"
    "  reg 1B               Register lesen (hex)"));
}

// =============================================================================
// Senden (Phase 4) – NUR auf ausdrücklichen Befehl, immer genau EINE Sendung
// =============================================================================
static int32_t txBuf[1024];

void printPacketFields(const Packet &p) {
  static const char *modeName[4] = {"aus", "MAN", "AUTO", "ECO?"};
  auto fanName = [](uint8_t v) -> String { return v == 0 ? String("aus") : v == 6 ? String("auto") : String(v); };
  Serial.printf("  %02X %02X %02X %02X %02X %02X %02X  = Modus %s, Stufe %u, Lüfter 1 %s, Lüfter 2 %s\n",
                p.b[0], p.b[1], p.b[2], p.b[3], p.b[4], p.b[5], p.b[6], modeName[p.b[3] & 3],
                mcz::power(p), fanName(mcz::fan(p)).c_str(), fanName(mcz::fan2(p)).c_str());
}

bool transmitPacket(const Packet &p) {
  // Frequenz so, wie sie am Chip WIRKLICH eingestellt ist (nicht der Sollwert): 26-MHz-Quarz, Kanal 0.
  const uint32_t frf = ((uint32_t)radio.SPIreadRegister(RADIOLIB_CC1101_REG_FREQ2) << 16) |
                       ((uint32_t)radio.SPIreadRegister(RADIOLIB_CC1101_REG_FREQ1) << 8) |
                       radio.SPIreadRegister(RADIOLIB_CC1101_REG_FREQ0);
  const uint32_t chipHz = (uint32_t)((uint64_t)frf * 26000000ULL / 65536ULL);
  if (radio.SPIreadRegister(RADIOLIB_CC1101_REG_CHANNR) != 0) {
    Serial.println(F("GESPERRT: Kanalnummer am Chip ist nicht 0 – nichts gesendet."));
    return false;
  }
  if (const char *why = mcz::sendeSperre(p, txAddr, haveTxAddr, txAddrEmpfangen, chipHz)) {
    Serial.printf("GESPERRT: %s – nichts gesendet.\n", why);
    return false;
  }
  if (!cfg.ook) { Serial.println(F("Senden nur im OOK-Modus ('m ook').")); return false; }
  const int n = mcz::buildTransmission(p, txBuf, 1024);
  captureOff();
  radio.standby();
  int16_t st = radio.setOutputPower(txPowerDbm);
  if (st == RADIOLIB_ERR_NONE) st = radio.transmitDirectAsync();
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("FEHLER Sender: RadioLib-Code %d – nichts gesendet\n", st);
    applyRadio();
    return false;
  }
  // Ab jetzt liest der CC1101 GDO0 als Dateneingang: HIGH = Träger an, LOW = aus.
  digitalWrite(PIN_GDO0, LOW);
  pinMode(PIN_GDO0, OUTPUT);
  uint32_t t = micros();
  for (int i = 0; i < n; i++) {
    digitalWrite(PIN_GDO0, txBuf[i] > 0 ? HIGH : LOW);
    t += (uint32_t)abs(txBuf[i]);
    while ((int32_t)(micros() - t) < 0) { }      // aktiv warten = exakte Pulslängen (~0,5 s gesamt)
  }
  digitalWrite(PIN_GDO0, LOW);
  radio.standby();                                // Sender AUS
  pinMode(PIN_GDO0, INPUT);
  lastTxMs = millis();
  applyRadio();                                   // zurück auf Empfang
  return true;
}

// Diagnose OHNE Ausstrahlung: Chip in den Sendezustand, Datenpin bleibt LOW
// (OOK: LOW = PATABLE[0] = 0x00 = Verstärker aus). Liest den Zustand aus.
// Leitplanken-Prüfung für JEDES Paket, das gesendet werden soll.
// Gibt einen Grund zurück, wenn es verboten ist, sonst nullptr.
const char *violatesLimits(const Packet &p) {
  const uint8_t mode = p.b[3] & 3;
  if (mode == 3) return "Modus ECO/unbekannt wird nicht gesendet";
  if (mode != 0 && mcz::power(p) > MAX_STUFE) return "Stufe über der Obergrenze";
  if (mode != 0 && (mcz::power(p) < 1 || mcz::power(p) > 5)) return "Stufe ungültig";
  if (mcz::fan(p) > 6 || mcz::fan2(p) > 6) return "Lüfterwert ungültig";
  if (mode != 0 && mcz::fan(p) != 6 && mcz::fan2(p) != 6) return "mindestens ein Lüfter muss auf auto stehen";
  return nullptr;
}

// send l1 <0-6> | send l2 <0-6> | send stufe <1-5> | send aus | send vorlage
void handleSend(const String &arg) {
  // send zustand <aus|man> <stufe 1-5> <l1 0-6> <l2 0-6>  – baut das Paket komplett selbst
  if (arg.startsWith("zustand")) {
    char m[8] = {0};
    int st = -1, l1 = -1, l2 = -1;
    const int nArgs = sscanf(arg.c_str(), "zustand %7s %d %d %d", m, &st, &l1, &l2);
    const String ms(m);
    uint8_t mode;
    if (ms == "aus") mode = 0; else if (ms == "man") mode = 1;
    else { Serial.println(F("send zustand <aus|man> <stufe 1-5> <l1 0-6> <l2 0-6>   (6 = auto)")); return; }
    if (nArgs < 4 || st < 1 || st > 5 || l1 < 0 || l1 > 6 || l2 < 0 || l2 > 6) {
      Serial.println(F("send zustand <aus|man> <stufe 1-5> <l1 0-6> <l2 0-6>   (6 = auto)"));
      return;
    }
    if (lastTxMs && millis() - lastTxMs < 3000) { Serial.println(F("Bitte mind. 3 s zwischen zwei Sendungen.")); return; }
    Packet p;
    memcpy(p.b, txAddr, 3);
    p.b[3] = (uint8_t)((l1 << 5) | (st << 2) | mode);
    p.b[4] = (uint8_t)(0x80 | (l2 << 3));          // Bit 7 = wie Tastendruck, Lüfter 3 = 0
    mcz::setCrc(p);
    if (const char *why = violatesLimits(p)) { Serial.printf("GESPERRT: %s – nichts gesendet.\n", why); return; }
    Serial.printf("SENDE einmal mit %d dBm:\n", txPowerDbm);
    printPacketFields(p);
    if (transmitPacket(p)) Serial.println(F("GESENDET. Der Ofen bestätigt nicht – Wirkung bitte am Ofen prüfen."));
    return;
  }
  if (!haveLastRx) {
    Serial.println(F("Keine Vorlage: erst an der Fernbedienung etwas ändern, damit der ESP den Ofenzustand kennt."));
    return;
  }
  char what[16] = {0};
  int val = -1;
  sscanf(arg.c_str(), "%15s %d", what, &val);
  const String w(what);
  Packet p = lastRx;
  if (w != "vorlage" && (!haveTxAddr || memcmp(lastRx.b, txAddr, 3) != 0)) {
    Serial.println(F("Vorlage stammt nicht von der eigenen Adresse – nichts gesendet. Erst: addr XX XX XX"));
    return;
  }
  if (w == "vorlage") { Serial.println(F("Vorlage:")); printPacketFields(p); return; }
  if (lastTxMs && millis() - lastTxMs < 3000) { Serial.println(F("Bitte mind. 3 s zwischen zwei Sendungen.")); return; }
  if ((w == "l1" || w == "l2") && val >= 0 && val <= 6) {
    if (w == "l1") mcz::setFan(p, val); else mcz::setFan2(p, val);
  } else if (w == "stufe" && val >= 1 && val <= 5) {
    mcz::setPower(p, val);
  } else if (w == "aus") {
    p.b[3] &= 0xFC;                                // Modus-Bits 00 = aus
    mcz::setCrc(p);
  } else {
    Serial.println(F("send l1 <0-6> | send l2 <0-6> | send stufe <1-5> | send aus | send vorlage  (0 = aus, 6 = auto)"));
    return;
  }
  mcz::setKeyFlag(p, true);                        // wie ein Tastendruck (Byte 5 Bit 7)
  if (const char *why = violatesLimits(p)) { Serial.printf("GESPERRT: %s – nichts gesendet.\n", why); return; }
  Serial.println(F("Vorlage (letztes Paket der Fernbedienung):"));
  printPacketFields(lastRx);
  Serial.printf("SENDE einmal mit %d dBm:\n", txPowerDbm);
  printPacketFields(p);
  if (transmitPacket(p)) {
    Serial.println(F("GESENDET. Der Ofen bestätigt nicht – Wirkung bitte am Ofen prüfen."));
  }
}

void handleCommand(String line) {
  line.trim();
  if (line.isEmpty()) return;
  const int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String arg = sp < 0 ? "" : line.substring(sp + 1);
  cmd.toLowerCase();
  arg.trim();

  if (cmd == "help" || cmd == "?") { printHelp(); return; }
  if (cmd == "status") { printStatus(); return; }

  if (cmd == "f") {
    const float mhz = arg.toFloat();
    cfg.freqHz = (uint32_t)(mhz * 1e6f + 0.5f);
  } else if (cmd == "m") {
    arg.toLowerCase();
    if (arg == "ook" || arg == "ask") cfg.ook = true;
    else if (arg == "fsk") cfg.ook = false;
    else { Serial.println(F("m ook  oder  m fsk")); return; }
  } else if (cmd == "dev") {
    cfg.fskDevHz = (uint32_t)(arg.toFloat() * 1000.0f);
  } else if (cmd == "bw") {
    cfg.rxBwHz = (uint32_t)(arg.toFloat() * 1000.0f);
  } else if (cmd == "br") {
    cfg.bitRate = arg.toInt();
  } else if (cmd == "t") {
    const float v = arg.toFloat();
    if (v < 0) cfg.trigAbs = v; else { cfg.trigAbs = NAN; cfg.trigDb = v; }
    printStatus();
    return;
  } else if (cmd == "gap") {
    cfg.gapMs = arg.toInt();
    printStatus();
    return;
  } else if (cmd == "noise") {
    Serial.println(F("Messe Rauschboden – keine Taste drücken ..."));
    measureNoise();
    printStatus();
    return;
  } else if (cmd == "addr") {
    unsigned a = 0, b = 0, c = 0;
    if (sscanf(arg.c_str(), "%x %x %x", &a, &b, &c) == 3 && a < 256 && b < 256 && c < 256) {
      const uint8_t neu[3] = {(uint8_t)a, (uint8_t)b, (uint8_t)c};
      if (mcz::istPlatzhalter(neu)) { Serial.println(F("Das ist der Platzhalter – die Adresse DEINER Fernbedienung eingeben.")); return; }
      memcpy(txAddr, neu, 3); haveTxAddr = true;
      txAddrEmpfangen = false;   // Gegenprobe NACH dem Setzen: erst ein neues Paket der eigenen Fernbedienung zählt
    } else if (!arg.isEmpty()) { Serial.println(F("addr XX XX XX  (eigene Funkadresse, 3 Bytes hex)")); return; }
    // Adresse bewusst nicht zurückgeben (Bildschirmfotos, Logs)
    Serial.printf("Eigene Adresse: %s\n", !haveTxAddr ? "NICHT gesetzt – Senden gesperrt"
                  : txAddrEmpfangen ? "gesetzt und von der Fernbedienung bestätigt"
                                    : "gesetzt, aber noch nicht empfangen – an der Fernbedienung etwas ändern");
    return;
  } else if (cmd == "send") {
    handleSend(arg);
    return;
  } else if (cmd == "pwr") {
    const int v = arg.toInt();
    if (v == -30 || v == -20 || v == -15 || v == -10 || v == 0) {
      txPowerDbm = v;
      Serial.printf("Sendeleistung %d dBm\n", txPowerDbm);
    } else {
      Serial.println(F("pwr -30 | -20 | -15 | -10 | 0   (mehr als 0 dBm bewusst gesperrt)"));
    }
    return;
  } else if (cmd == "raw") {
    rawAlways = !rawAlways;
    Serial.printf("Rohdaten bei jedem Paket: %s\n", rawAlways ? "AN" : "AUS (nur wenn Dekodieren scheitert)");
    return;
  } else if (cmd == "rssi") {
    Serial.println(F("RSSI live (10 s):"));
    for (int i = 0; i < 100; i++) { Serial.printf("  %.1f dBm\n", readRssi()); delay(100); }
    return;
  } else if (cmd == "scan") {
    float a = 433.0f, b = 435.5f; long step = 50, secs = 10;
    if (arg.length()) sscanf(arg.c_str(), "%f %f %ld %ld", &a, &b, &step, &secs);
    runScan(a, b, step, secs);
    return;
  } else if (cmd == "reg") {
    unsigned int addr = 0, val = 0;
    const int nArgs = sscanf(arg.c_str(), "%x %x", &addr, &val);
    // Nur lesen: Schreiben könnte Frequenz, Kanal oder Leistung an der Sendesperre vorbei ändern.
    if (nArgs != 1 || addr > 0x3D) { Serial.println(F("reg <adresse hex>   (nur lesen)")); return; }
    Serial.printf("Register 0x%02X = 0x%02X\n", addr, radio.SPIreadRegister(addr));
    return;
  } else {
    Serial.println(F("Unbekannter Befehl – 'help' zeigt alle."));
    return;
  }

  // Funk-Einstellung geändert -> übernehmen und Rauschboden neu messen,
  // weil der sich mit Frequenz/Bandbreite/Modulation ändert.
  if (applyRadio()) {
    measureNoise();
    printStatus();
  }
}

// =============================================================================
// setup / loop
// =============================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  // WLAN komplett aus: spart Störungen und Interrupt-Verzögerungen. WLAN
  // kommt erst in Phase 5.
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();

  Serial.println();
  Serial.println(F("MCZ-Ofen-Funk – Phase 2-4: Empfangen + Senden NUR auf Befehl"));

  ConfigFSK_t rc;                      // Startwerte für RadioLib (Einheiten: Hz)
  rc.frequency = cfg.freqHz;
  rc.bitRate = cfg.bitRate;
  rc.frequencyDeviation = cfg.fskDevHz;
  rc.receiverBandwidth = cfg.rxBwHz;
  rc.power = -30;                      // kleinste Sendeleistung – nur zur Sicherheit,
                                       // gesendet wird in diesem Sketch ohnehin nicht
  const int16_t st = radio.begin(rc);
  if (st != RADIOLIB_ERR_NONE) {
    Serial.printf("FEHLER: CC1101 nicht gestartet (RadioLib-Code %d). Phase-1-Check laufen lassen!\n", st);
    while (true) delay(1000);
  }
  if (!applyRadio()) while (true) delay(1000);

  Serial.println(F("Messe Rauschboden – keine Taste drücken ..."));
  measureNoise();
  printStatus();
  printHelp();
  Serial.println(F("Bereit. Taste an der Fernbedienung drücken."));
}

void loop() {
  // ---- Serial-Befehle einsammeln (zeilenweise, blockiert nicht) ----
  static String line;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') { handleCommand(line); line = ""; }
    else if (line.length() < 64) line += c;
  }

  // ---- Trigger-Logik, ca. 1x pro Millisekunde ----
  // Zustand LEISE: warten, bis RSSI über die Schwelle steigt.
  // Zustand AKTIV: Signal läuft; endet nach cfg.gapMs Stille.
  static bool active = false;
  static uint32_t startHead, startMs, lastLoudMs, samples;
  static float peak, sum;
  static uint32_t lastPoll = 0;

  const uint32_t nowUs = micros();
  if (nowUs - lastPoll < 1000) return;
  lastPoll = nowUs;

  const float rssi = readRssi();
  const float thr = threshold();
  const uint32_t ms = millis();

  if (!active) {
    if (rssi > thr) {
      active = true;
      // Vorlauf: die letzten ~16 Flanken vor dem Trigger mitnehmen, weil der
      // RSSI-Wert dem Signal ein paar hundert µs hinterherhinkt.
      const uint32_t h = head;
      startHead = h > 16 ? h - 16 : 0;
      startMs = lastLoudMs = ms;
      captureStartMs = ms;
      peak = rssi; sum = 0; samples = 0;
    } else {
      // Rauschboden langsam nachführen (gleitender Mittelwert), nur in Ruhe
      noiseFloor = noiseFloor * 0.999f + rssi * 0.001f;
    }
    return;
  }

  // AKTIV
  if (rssi > peak) peak = rssi;
  sum += rssi; samples++;
  if (rssi > thr - 3.0f) lastLoudMs = ms;      // 3 dB Hysterese gegen Flackern

  const uint32_t h = head;
  const bool full = (h - startHead) > (BUF_N - 64);
  if (ms - lastLoudMs >= cfg.gapMs || full) {
    active = false;
    reportCapture(startHead, h, peak, samples ? sum / samples : peak, ms - startMs, full);
  }
}
