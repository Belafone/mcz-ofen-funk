// =============================================================================
// Sensortest: DHT11-Modul an D4 (GPIO2)
// =============================================================================
// Liest alle 3 Sekunden Temperatur und Luftfeuchte und gibt sie aus.
// Der DHT11 darf laut Datenblatt höchstens ca. 1x pro Sekunde gelesen werden.
// Genauigkeit laut Datenblatt: ±2 °C, ±5 % rF, Auflösung 1 °C – zum Testen ok,
// für die spätere Regelung ist ein DS18B20 (±0,5 °C) geplant.
// =============================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <DHT.h>

constexpr uint8_t PIN_DHT = 2;   // D4
DHT dht(PIN_DHT, DHT11);

uint32_t ok = 0, fehler = 0;

void setup() {
  Serial.begin(115200);
  delay(200);
  WiFi.mode(WIFI_OFF);
  Serial.println();
  Serial.println(F("MCZ-Ofen-Funk – Sensortest DHT11 an D4"));
  dht.begin();
  delay(1500);   // DHT11 braucht nach dem Einschalten ca. 1 s
}

void loop() {
  const float t = dht.readTemperature();
  const float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    fehler++;
    Serial.printf("DHT FEHLER: keine Antwort (ok %lu / fehler %lu) – Kabel S->D4, +->3V3, -->GND prüfen\n",
                  (unsigned long)ok, (unsigned long)fehler);
  } else {
    ok++;
    Serial.printf("DHT  Temperatur %.1f °C  Luftfeuchte %.0f %%  (ok %lu / fehler %lu)\n",
                  t, h, (unsigned long)ok, (unsigned long)fehler);
  }
  delay(3000);
}
