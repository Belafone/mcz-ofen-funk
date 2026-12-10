// =============================================================================
// Phase 1 – Hardware-Check CC1101 an NodeMCU ESP8266
// =============================================================================
// Ziel: Prüfen, ob alle 8 Leitungen zwischen CC1101 und NodeMCU stimmen.
// Dafür wird der CC1101 bewusst OHNE Bibliothek per rohem SPI angesprochen –
// so liegt ein Fehler eindeutig an der Verkabelung, nicht an Fremdcode.
//
// Jede Prüfung testet bestimmte Leitungen:
//   1. CHIP_RDYn  – Chip meldet "bereit"           -> VCC, GND, CSN, MISO
//   2. PARTNUM/VERSION auslesen                    -> SCK, MOSI, MISO
//   3. Reset-Standardwerte auslesen                -> MISO liefert echte Daten
//   4. Schreiben + Zurücklesen                     -> MOSI überträgt richtig
//   5. GDO0 / GDO2 auf LOW und HIGH zwingen        -> die beiden Datenleitungen
//
// Alle Registeradressen und Standardwerte stammen aus dem TI-Datenblatt
// CC1101 (SWRS061), Abschnitte 10 (SPI) und 29 (Register).
// =============================================================================

#include <Arduino.h>
#include <SPI.h>

// ---- Pins (NodeMCU-Beschriftung -> GPIO) ------------------------------------
// SCK (D5/GPIO14), MOSI (D7/GPIO13), MISO (D6/GPIO12) belegt die Hardware-SPI
// des ESP8266 automatisch. CSN steuern wir selbst, weil wir zwischen "CSN auf
// LOW" und "erstes Byte" auf den Chip warten müssen (siehe waitMisoLow).
constexpr uint8_t PIN_CSN  = 15;  // D8
constexpr uint8_t PIN_MISO = 12;  // D6
constexpr uint8_t PIN_GDO0 = 5;   // D1
constexpr uint8_t PIN_GDO2 = 4;   // D2

// ---- CC1101-Register ---------------------------------------------------------
// Konfigurationsregister (0x00–0x2E): lesen mit gesetztem Bit 7 (0x80).
constexpr uint8_t REG_IOCFG2 = 0x00;  // Funktion von Pin GDO2
constexpr uint8_t REG_IOCFG1 = 0x01;  // Funktion von Pin GDO1 (= MISO, hier unbenutzt)
constexpr uint8_t REG_IOCFG0 = 0x02;  // Funktion von Pin GDO0
constexpr uint8_t REG_SYNC1  = 0x04;  // Sync-Wort, oberes Byte
constexpr uint8_t REG_SYNC0  = 0x05;  // Sync-Wort, unteres Byte

// Status-Register (0x30–0x3D). FALLE: Die Adressen 0x30–0x3D sind doppelt
// belegt. Ohne "Burst"-Bit (0x40) versteht der Chip 0x30 als BEFEHL
// ("Strobe") – 0x30 wäre dann ein Reset! Deshalb lesen wir mit 0xC0.
constexpr uint8_t STATUS_PARTNUM = 0x30;
constexpr uint8_t STATUS_VERSION = 0x31;

constexpr uint8_t STROBE_SRES = 0x30;  // Befehl: Software-Reset

constexpr uint8_t FLAG_READ  = 0x80;
constexpr uint8_t FLAG_BURST = 0x40;

// GDOx-Einstellung 0x2F = "Pin fest auf LOW". Bit 6 (0x40) invertiert den Pin,
// 0x6F heißt also "fest auf HIGH". (Datenblatt Tabelle 41, Wert 47.)
constexpr uint8_t GDO_FORCE_LOW  = 0x2F;
constexpr uint8_t GDO_FORCE_HIGH = 0x6F;

// 1 MHz SPI-Takt: weit unter dem Maximum (10 MHz), damit lose Steckbrett-
// Kabel keine Rolle spielen. Für einen Check zählt Robustheit, nicht Tempo.
const SPISettings spiCfg(1000000, MSBFIRST, SPI_MODE0);

// -----------------------------------------------------------------------------
// Nach "CSN auf LOW" zieht der CC1101 seine MISO-Leitung auf LOW, sobald sein
// Quarz stabil läuft ("CHIP_RDYn"). Bleibt MISO HIGH, ist der Chip nicht da:
// kein Strom, CSN nicht verbunden oder MISO nicht verbunden.
// -----------------------------------------------------------------------------
bool waitMisoLow(uint32_t timeoutUs = 5000) {
  const uint32_t start = micros();
  while (digitalRead(PIN_MISO) == HIGH) {
    if (micros() - start > timeoutUs) return false;
  }
  return true;
}

// Eine SPI-Übertragung: CSN runter, auf Chip warten, Bytes schieben, CSN hoch.
// Gibt false zurück, wenn der Chip nicht "bereit" meldet.
bool spiTransfer(uint8_t header, uint8_t data, uint8_t &result) {
  SPI.beginTransaction(spiCfg);
  digitalWrite(PIN_CSN, LOW);
  const bool ready = waitMisoLow();
  if (ready) {
    SPI.transfer(header);          // Adresse + Lese/Schreib-Bits
    result = SPI.transfer(data);   // beim Lesen: Antwort; beim Schreiben: Wert
  }
  digitalWrite(PIN_CSN, HIGH);
  SPI.endTransaction();
  return ready;
}

uint8_t readReg(uint8_t addr) {
  uint8_t v = 0xFF;
  spiTransfer(addr | FLAG_READ, 0x00, v);
  return v;
}

uint8_t readStatus(uint8_t addr) {
  uint8_t v = 0xFF;
  spiTransfer(addr | FLAG_READ | FLAG_BURST, 0x00, v);
  return v;
}

void writeReg(uint8_t addr, uint8_t value) {
  uint8_t dummy;
  spiTransfer(addr, value, dummy);
}

// -----------------------------------------------------------------------------
// Reset nach Datenblatt Abschnitt 19.1.2 ("manueller Reset"): CSN kurz
// wackeln, 40 µs warten, dann SRES-Befehl senden und warten, bis der Chip
// MISO wieder auf LOW zieht (= Reset fertig). Danach stehen alle Register
// auf bekannten Standardwerten – die prüfen wir in Test 3.
// -----------------------------------------------------------------------------
bool resetChip() {
  SPI.beginTransaction(spiCfg);
  digitalWrite(PIN_CSN, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_CSN, HIGH);
  delayMicroseconds(40);
  digitalWrite(PIN_CSN, LOW);
  bool ok = waitMisoLow();
  if (ok) {
    SPI.transfer(STROBE_SRES);
    ok = waitMisoLow();
  }
  digitalWrite(PIN_CSN, HIGH);
  SPI.endTransaction();
  return ok;
}

// Hilfsausgabe: "IOCFG2  0x29  (erwartet 0x29)  OK"
bool expectByte(const char *name, uint8_t got, uint8_t want) {
  const bool ok = (got == want);
  Serial.printf("    %-8s 0x%02X  (erwartet 0x%02X)  %s\n", name, got, want,
                ok ? "OK" : "FALSCH");
  return ok;
}

// =============================================================================
// Der eigentliche Check – läuft beim Start und danach alle 10 Sekunden.
// So kannst du bei laufendem Monitor an Kabeln wackeln und siehst sofort,
// ob ein Wackelkontakt das Ergebnis kippt.
// =============================================================================
void runCheck() {
  int failed = 0;
  Serial.println();
  Serial.println(F("================ CC1101 Hardware-Check ================"));

  // ---- Test 1: Ist der Chip überhaupt da? ----------------------------------
  Serial.println(F("[1] Reset + CHIP_RDYn (VCC, GND, CSN, MISO)"));
  if (!resetChip()) {
    Serial.println(F("    FEHLER: MISO bleibt HIGH – der Chip antwortet nicht."));
    Serial.println(F("    Prüfen: VCC an 3V3? GND? CSN an D8? MISO an D6?"));
    Serial.println(F("    Weitere Tests übersprungen (ohne Antwort sinnlos)."));
    Serial.println(F("ERGEBNIS: FEHLGESCHLAGEN"));
    return;
  }
  Serial.println(F("    OK – Chip meldet sich bereit."));

  // ---- Test 2: Wer bist du? ------------------------------------------------
  // PARTNUM ist laut Datenblatt immer 0x00. VERSION ist laut Datenblatt 0x14;
  // ältere Chips und manche Nachbauten liefern 0x04 – beides ist ein CC1101.
  // 0xFF bei beiden = MISO hängt auf HIGH; 0x00 bei beiden = verdächtig,
  // Test 3 klärt das.
  Serial.println(F("[2] PARTNUM / VERSION (SCK, MOSI, MISO)"));
  const uint8_t partnum = readStatus(STATUS_PARTNUM);
  const uint8_t version = readStatus(STATUS_VERSION);
  Serial.printf("    PARTNUM  0x%02X  (erwartet 0x00)\n", partnum);
  Serial.printf("    VERSION  0x%02X  (erwartet 0x14, ältere/Nachbau: 0x04)\n", version);
  if (partnum != 0x00 || (version != 0x14 && version != 0x04)) {
    Serial.println(F("    FALSCH – unerwartete Kennung."));
    failed++;
  } else {
    Serial.println(F("    OK"));
  }

  // ---- Test 3: Standardwerte nach Reset ------------------------------------
  // Fünf Register mit bekannten, VERSCHIEDENEN Werten. Wenn alle stimmen,
  // liefert MISO echte Daten und nicht zufällig ein konstantes Bitmuster.
  Serial.println(F("[3] Standardwerte nach Reset (MISO-Daten)"));
  bool t3 = true;
  t3 &= expectByte("IOCFG2", readReg(REG_IOCFG2), 0x29);
  t3 &= expectByte("IOCFG1", readReg(REG_IOCFG1), 0x2E);
  t3 &= expectByte("IOCFG0", readReg(REG_IOCFG0), 0x3F);
  t3 &= expectByte("SYNC1",  readReg(REG_SYNC1),  0xD3);
  t3 &= expectByte("SYNC0",  readReg(REG_SYNC0),  0x91);
  if (!t3) failed++;

  // ---- Test 4: Schreiben und zurücklesen -----------------------------------
  // 0x55 = 01010101, 0xAA = 10101010: Jedes Bit wird einmal 0 und einmal 1.
  // Kommt etwas anderes zurück, kommen die Bits auf MOSI nicht sauber an.
  Serial.println(F("[4] Schreiben + Zurücklesen (MOSI)"));
  bool t4 = true;
  writeReg(REG_SYNC1, 0x55);
  t4 &= expectByte("SYNC1", readReg(REG_SYNC1), 0x55);
  writeReg(REG_SYNC1, 0xAA);
  t4 &= expectByte("SYNC1", readReg(REG_SYNC1), 0xAA);
  writeReg(REG_SYNC1, 0xD3);  // Standardwert wiederherstellen
  if (!t4) failed++;

  // ---- Test 5: GDO0 und GDO2 -----------------------------------------------
  // Wir befehlen dem CC1101, beide Pins fest auf LOW bzw. HIGH zu legen, und
  // lesen am ESP nach. Der interne Pull-up am ESP sorgt dafür, dass ein NICHT
  // verbundenes Kabel immer HIGH liest – der LOW-Test fällt dann durch.
  Serial.println(F("[5] Datenleitungen GDO0 (D1) und GDO2 (D2)"));
  bool t5 = true;
  writeReg(REG_IOCFG0, GDO_FORCE_LOW);
  writeReg(REG_IOCFG2, GDO_FORCE_LOW);
  delayMicroseconds(50);
  const int g0low = digitalRead(PIN_GDO0);
  const int g2low = digitalRead(PIN_GDO2);
  writeReg(REG_IOCFG0, GDO_FORCE_HIGH);
  writeReg(REG_IOCFG2, GDO_FORCE_HIGH);
  delayMicroseconds(50);
  const int g0high = digitalRead(PIN_GDO0);
  const int g2high = digitalRead(PIN_GDO2);
  const bool g0ok = (g0low == LOW && g0high == HIGH);
  const bool g2ok = (g2low == LOW && g2high == HIGH);
  Serial.printf("    GDO0  LOW-Befehl: %d  HIGH-Befehl: %d  %s\n", g0low, g0high,
                g0ok ? "OK" : "FALSCH (Kabel Pin 3 -> D1 prüfen)");
  Serial.printf("    GDO2  LOW-Befehl: %d  HIGH-Befehl: %d  %s\n", g2low, g2high,
                g2ok ? "OK" : "FALSCH (Kabel Pin 8 -> D2 prüfen)");
  t5 = g0ok && g2ok;
  if (!t5) failed++;

  // Alles zurück auf Werkseinstellung, damit der Chip in Ruhe ist.
  resetChip();

  Serial.println(F("--------------------------------------------------------"));
  if (failed == 0) {
    Serial.println(F("ERGEBNIS: ALLE 5 PRÜFUNGEN OK – Verkabelung stimmt."));
  } else {
    Serial.printf("ERGEBNIS: %d von 5 Prüfungen FALSCH – siehe oben.\n", failed);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);  // dem USB-Seriell-Wandler Zeit geben

  pinMode(PIN_CSN, OUTPUT);
  digitalWrite(PIN_CSN, HIGH);          // CC1101 abgewählt
  pinMode(PIN_GDO0, INPUT_PULLUP);
  pinMode(PIN_GDO2, INPUT_PULLUP);
  SPI.begin();                          // SCK=D5, MISO=D6, MOSI=D7

  Serial.println();
  Serial.println(F("MCZ-Ofen-Funk – Phase 1: Hardware-Check"));
  runCheck();
}

void loop() {
  static uint32_t last = millis();
  if (millis() - last >= 10000) {
    last = millis();
    runCheck();
  }
}
