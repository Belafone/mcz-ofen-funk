# Hardware

## Einkaufsliste
| Teil | Hinweis |
|---|---|
| NodeMCU ESP8266 (ESP-12F, USB-Wandler CP2102) | andere ESP8266-Boards gehen auch, dann Pins anpassen |
| CC1101-Funkmodul **433 MHz** mit SMA-Antenne (8 Pins, Bauform wie E07-M1101D) | Es gibt gleich aussehende Module für 868 MHz – auf „433“ achten |
| DHT11-Temperaturmodul (3 Pins, mit Platine) | nur für den Auto-Betrieb; grob (±2 °C). Ein anderer Fühler (z. B. DS18B20) braucht eine andere Sensor-Konfiguration in `ofen.yaml` |
| Steckbrücken (Buchse–Buchse) | |
| USB-Netzteil 5 V, mind. 1 A, + Micro-USB-Kabel | ein normales Handy-Ladegerät reicht |

## Verkabelung
| CC1101 Pin | Signal | NodeMCU | GPIO | Zweck |
|---:|---|---|---|---|
| 1 | GND | GND | – | Masse |
| 2 | VCC | **3V3** | – | Versorgung, **nie 5 V** |
| 3 | GDO0 | D1 | GPIO5 | Daten (Empfang und Senden) |
| 4 | CSN | D8 | GPIO15 | SPI-Chipauswahl |
| 5 | SCK | D5 | GPIO14 | SPI-Takt |
| 6 | MOSI | D7 | GPIO13 | SPI ESP → CC1101 |
| 7 | MISO | D6 | GPIO12 | SPI CC1101 → ESP |
| 8 | GDO2 | D2 | GPIO4 | Status (derzeit ungenutzt) |

| DHT11 | NodeMCU |
|---|---|
| VCC (+) | 3V3 |
| GND (−) | GND |
| DATA (S) | D4 (GPIO2) |

Das DHT11-Modul hat den nötigen Pull-up-Widerstand schon auf der Platine.

**Drei Fallen:**
- Der CC1101 verträgt nur 3,3 V. An 5 V geht er kaputt.
- D8 (GPIO15) muss beim Einschalten LOW sein, sonst startet der ESP8266 nicht. Die NodeMCU hat dafür
  einen Pull-down; der CC1101 stört nicht.
- D1 wird von Empfang und Senden gemeinsam benutzt. Das ist gewollt: Der CC1101 schaltet den Pin um
  (`allow_other_uses` in `ofen.yaml`).

## Erster Test (sendet nichts)
```sh
pio run -e check -t upload
pio device monitor        # 115200 Baud, beenden mit Strg+C
```
Das Prüfprogramm spricht den CC1101 über rohes SPI an und prüft alle Leitungen. Erwartet:
`ERGEBNIS: ALLE 5 PRÜFUNGEN OK – Verkabelung stimmt.` Meldet es `VERSION 0x04` statt `0x14`, ist das
ein älterer Chip oder ein Nachbau – funktioniert trotzdem.

## Antenne und Aufstellung
- Die Antenne immer anschrauben, bevor gesendet wird. Ohne Antenne geht die Sendeleistung nirgends
  hin und kann das Modul beschädigen.
- Gesendet wird mit 0 dBm (1 mW). Beim Autor reicht das durch eine Geschossdecke. Bei Stahlbeton oder großer Entfernung vorher prüfen: Mess-Firmware am geplanten
  Platz laufen lassen und schauen, ob die Pakete der Fernbedienung sauber ankommen (README).
- Nicht direkt an oder auf den Ofen stellen (Wärme). Für den Auto-Betrieb misst der Fühler die
  Raumtemperatur – also dort aufstellen, wo die Temperatur gelten soll, nicht neben der Heizung.

## Stromversorgung und Gehäuse
- Versorgung über den USB-Anschluss der NodeMCU mit einem normalen USB-Netzteil.
- Empfehlung: Offene Platinen nicht auf leitende
  oder brennbare Unterlagen legen; ein Gehäuse aus **Kunststoff** (Metall schirmt den Funk ab) mit
  Lüftungsschlitzen nehmen und den Fühler außerhalb oder an einer Öffnung anbringen, damit er nicht
  die Wärme des ESP misst.

## Bekannte Grenze
Bei den Versuchen ging einmal ein Befehl verloren; die Ursache ist offen (Wackelkontakt, Störer oder
Lage). Deshalb sendet die Firmware jede Änderung dreimal und wiederholt den Zustand alle 10 Minuten.
