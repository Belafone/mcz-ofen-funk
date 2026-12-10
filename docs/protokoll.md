# MCZ-Funkprotokoll – Stand 20.11.2026

Alles hier ist aus eigenen Mitschnitten abgeleitet (Rohdaten nicht veröffentlicht – sie enthalten die Funkadresse),
nichts stammt vom Hersteller. Status: **gemessen** = mehrfach reproduziert,
**Hypothese** = passt, aber nicht gezielt geprüft.

## Funkschicht (gemessen)
- 434,45–434,50 MHz (Scan-Spitze −28 dBm), OOK; Handbuch: 434,5 MHz
- Pro Tastendruck: ~100 ms Dauerträger, dann 5 identische Rahmen, 4,6 ms Pause
- T = 421 µs, Manchester (Halbbit = T, H→L = 1)
- Rahmen = 7 Blöcke; Block = 3 T HIGH (Sync) + 1 T LOW + 11 Bit:
  8 Datenbits (MSB zuerst) + Kennbit (nur Block 1 = 1) + gerade Parität über 9 Bit + Stoppbit 1

## Paket (7 Bytes)
| Byte | Inhalt | Status |
|---|---|---|
| 1–3 | `AA BB CC` (Platzhalter; jede Fernbedienung hat ihre eigene) – vermutlich Adresse der Fernbedienung (vgl. Anlernen im Handbuch) | Hypothese |
| 4, Bits 1–0 | Modus: 00 aus, 01 MAN, 10 AUTO (auch bei TIMER); ECO vermutlich 11 (RFXCOM: 0 aus/1 man/2 auto/3 eco) | gemessen außer ECO |
| 4, Bits 4–2 | Flammenleistung 1–5 als Binärzahl (C5, C9, CD, D1, D5) | gemessen |
| 4, Bits 7–5 | Lüftung: 0 = aus, 1–5 = Stufe, 6 = auto (05,25,45,65,85,A5,C5; Durchlauf 5→aus→5→auto) | gemessen |
| 5, Bits 5–3 | Lüfter 2 (Comfort Air hat 2 Ventilatoren): 0 aus, 1–5, 6 auto (A8,A0,98,90,88,80; B0 = auto). Lauf 8: 2× D, auto→aus→auto langsam | gemessen |
| 5, Bit 7 | vermutlich Piep (RFXCOM hat ein Beep-Feld); 0 nur bei Paketen ohne erkennbaren Tastendruck (AUTO-Nachregelung) | Hypothese |
| 5, Bits 2–0 | vermutlich Lüfter 3 (RFXCOM-Subtyp „3 Gebläse“); bei uns immer 0 | Hypothese |
| 5, Bit 6 | immer 0 | offen |
| 6–7 | CRC-16/XMODEM (Poly 0x1021, Init 0, nicht gespiegelt) über Byte 1–5, big-endian | gemessen, 100 % Treffer |

## Kein Rolling Code (gemessen)
Gleiche Pakete kehren über Stunden bitgenau wieder (z. B. `AA BB CC C5 B0 9E E8`).

## Die Fernbedienung sendet ihren Zustand, nicht die Taste (gemessen)
Rauf/Runter liefert „Stufe = n“, An/Aus liefert das ganze Paket mit geändertem Bit 0.

## Rückkanal: Ofen sendet nichts zurück (gemessen, mit Einschränkung)
Lauf 7 (20.11.): 14 Pakete der Fernbedienung, Schwelle −75 dBm, Ofen am Hauptschalter an –
kein einziges weiteres Signal. Einschränkung: gilt für 434,48 MHz ± ~160 kHz und Signale
stärker als −75 dBm. Die vier schwachen ~200-ms-Signale aus Lauf 5 traten auch ohne
Tastendruck auf → vermutlich Fremdgerät.

## Sendeverhalten der Fernbedienung (gemessen)
- Brennstufe und Lüftung: ein Paket pro Druck auf C (Lauf 7: 14 Drücke → 14 Pakete)
- An/Aus: Taste A halten, bis das Display wechselt
- In Lauf 5 kamen bei Lüftungsänderungen nur 3 von ~12 Drücken an – Ursache unklar

## Abgleich mit öffentlichen Quellen (RFXCOM Thermostat4, HA-Forum, Domoticz)
- Übereinstimmung: 3-Byte-Adresse der Fernbedienung;
  Lüfter 0–6 mit 6 = auto; Leistung 1–5; Modus 0/1/2 = aus/manuell/auto; kein Rückkanal.
- Widerspruch: Die RFXCOM-„Sequenznummer“ steckt NICHT im Funkpaket. Gemessen: identische Pakete
  kehren über Stunden bitgenau wieder; kein Byte zählt hoch. Die Nummer gehört zum seriellen
  Protokoll zwischen PC und RFXCOM-Gerät.
- AUTO: Die Fernbedienung ist das Thermostat; Solltemperaturänderungen werden nicht gesendet,
  nur ihre Entscheidung (Leistung/Modus), auch ohne Tastendruck.
  → Beim Senden per ESP die Originalfernbedienung nicht in AUTO lassen bzw. Batterie raus,
  sonst überschreibt sie unsere Befehle.

## AUTO-Regelung der Fernbedienung (gemessen 20.11.2026, Lauf 11, Log mit Uhrzeiten)
Die Fernbedienung ist das Thermostat. Sie sendet nie eine Temperatur, nur ihre Entscheidung.
| Situation | Verhalten |
|---|---|
| Raum 23 °C, Soll 30 °C | Stufe 3 → 4 → 5, **eine Stufe pro Minute**, dann Ruhe |
| Raum 22 °C, Soll 24 °C | bleibt auf 5, 6 min kein Paket (kein Herunterregeln bei 2 K Abstand) |
| Raum 22 °C, Soll 20 °C | Stufe 5 → 4 → 3 → 2 → 1, eine Stufe pro Minute; bleibt bei 1, **schaltet nicht aus** |
- Rechentakt 30 s (Board-Zeit 61, 121, 151, 181 … s); Paket nur bei Änderung.
- Automatische Pakete haben Byte 5 Bit 7 = 0 (`30`), Tastendrücke = 1 (`B0`) → passt zur Piep-Hypothese.
- Ungeklärt: 30 s nach Ende einer Rampe einmal Byte 5 Bits 2–0 = 001 (`31`), 30 s später wieder `30`
  (beide Rampen, 12:04:18 und 12:20:17).
- Nicht gemessen: Schaltschwelle/Hysterese rund um den Sollwert.

## Senden – erster Erfolg (20.11.2026, 13:55:59)
ESP + CC1101, 0 dBm, `send zustand man 1 6 5` → `AA BB CC C5 A8 0D D1` (bitgleich mit einem
Originalpaket). **Ofen startet** (vom Nutzer bestätigt). Voraussetzungen: Ofen-Schalter D auf REMOTE,
Pellets im Tank, Originalfernbedienung ohne Batterien.
Die beiden Fehlversuche davor (12:54/12:56) waren nicht aussagekräftig: Ofen leer und nicht auf REMOTE.
Leitplanken in der Firmware (gemessen, dass sie greifen): Stufe > 4 gesperrt, mind. ein Lüfter auf auto,
kein ECO, mind. 3 s zwischen Sendungen, Leistung max. 0 dBm.
- 14:09:42 `send zustand man 1 6 0` → `AA BB CC C5 80 A8 BB`: **Lüfter 2 wird leise** (Nutzer bestätigt).
  → Änderungen im laufenden Betrieb kommen an.
- 14:12–14:14 Lüfter 1 auf 5, beide auto, Lüfter 2 wieder 5: **alles hörbar umgesetzt** (Nutzer bestätigt).
- 14:14:57 `send zustand man 2 6 6` → `AA BB CC C9 B0 DB 85` (Stufe 2, bitgleich mit Originalpaket).
- 14:17:42 `send zustand aus 1 6 6` → `C4 B0 AD D9`: **nicht angekommen** (nach 12 min noch Pelletförderung).
- 14:30:09 dasselbe Paket erneut → **Ofen fährt herunter** (Nutzer bestätigt).
  Ursache des Verlusts unbekannt (Wackelkontakt? Störer? Lage/Antenne?). Konsequenz für Phase 5:
  Pakete sind absolute Zustände → Wiederholen ist harmlos (idempotent) → wichtige Befehle 2–3× senden.
- 14:31 Nutzer: keine Pelletförderung mehr (nach Aus-Befehl 14:30:09).
- 14:47 Nutzer: Ofen aus und still. Abschaltdauer ab angekommenem Befehl (14:30:09): 17 min.

## Temperaturfühler (Phase-5-Vorbereitung)
- 20.11. DHT11-Modul (ELEGOO-Kit) an D4/3V3/GND, Test-Env `dht`: 10/10 Messungen ok,
  26,3 → 25,7 °C fallend in 30 s, 40–42 % rF. Fallender Verlauf = Fühler war vorher erwärmt
  (Hand / evtl. kurz verpolt / Laptopnähe). Fernbedienung zeigte am Vormittag 22–23 °C.
  Liefert 0,1-°C-Schritte (neuere DHT11-Revision), Genauigkeit laut Datenblatt trotzdem ±2 °C.
