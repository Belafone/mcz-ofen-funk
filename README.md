# MCZ-Ofen-Funk

Ein ESP8266 mit CC1101-Funkmodul ersetzt die Funkfernbedienung eines MCZ-Pelletofens der
Comfort-Air-Reihe. Der Ofen lässt sich dann im Heimnetz über eine kleine Webseite bedienen – vom Handy
oder PC, ohne Cloud und ohne Home Assistant.

Das Funkprotokoll ist **selbst gemessen**, nicht vom Hersteller (Details: `docs/protokoll.md`).
Getestet ist das Ganze nur an **einem** Ofen, einem MCZ Nima Air.

## Bevor du das nachbaust

- **Experimentell und auf eigene Gefahr.** Keine Verbindung zu MCZ, keine Gewährleistung (siehe `LICENSE`).
- **Funk ist eine Einbahnstraße.** Der Ofen bestätigt nichts. Die Seite zeigt, was *gesendet* wurde – nie
  den echten Zustand des Ofens. Ob er wirklich an oder aus ist, siehst du nur am Ofen.
- **Nur ein Regler gleichzeitig.** Die Original-Fernbedienung sendet im Auto-Betrieb auch ohne Tastendruck
  und kann dabei ein Aus des ESP überschreiben. Deshalb die Fernbedienung stilllegen (Batterien raus),
  solange der ESP steuert. Umgekehrt wiederholt der ESP seinen Zustand alle 10 Minuten und stellt damit
  zurück, was jemand zwischendurch an der Fernbedienung geändert hat.
- **Ob ein Befehl wirkt, zeigt nur der Ofen.** Im Versuch kam ein Aus-Befehl einmal nicht an. Die Firmware
  sendet darum jede Änderung dreimal; trotzdem nach dem Ausschalten am Ofen nachsehen.
- **Notfall: am Ofen ausschalten**, wie es die Anleitung des Herstellers beschreibt. Nie den Stecker des
  Ofens ziehen – er braucht Strom, um sicher herunterzufahren.
- **Nur im Heimnetz betreiben.** Die Seite läuft über HTTP ohne Verschlüsselung. Kein Portforwarding im
  Router; Zugriff von unterwegs nur über ein VPN.
- **Auto schaltet bewusst nie aus.** Im Auto-Betrieb regelt der ESP nur die Stufe (1–4). Fällt der
  Temperaturfühler aus, geht er auf Stufe 1, nicht auf Aus.
- **Die Leitplanken sind kein Überhitzungsschutz.** Der ESP sendet nie Stufe 5 und immer mindestens einen
  Lüfter auf „auto“ – das schützt vor Bedienfehlern. Vor Überhitzung schützt allein der Ofen selbst.
- **Ein Neustart des ESP schaltet nie ein – aber aus.** Nach Stromausfall oder Update setzt der ESP die
  Betriebsart auf Aus und **sendet nach etwa 15 Sekunden aktiv Aus**. Ein Update während der Ofen heizt,
  schaltet ihn also ab. Ein eingeschalteter Timer bleibt eingeschaltet und startet den Ofen zur nächsten
  regulären Einschaltzeit wieder.
- **Timer bei Uhrsprüngen:** Kleine Verzögerungen bis 5 Minuten gelten als pünktlich (ein Ein um 06:00 kann
  also noch um 06:04 kommen). Springt die Uhr weiter, wird ein verpasstes Aus nachgeholt, ein verpasstes Ein
  nie; liegen beide im Sprung, gewinnt Aus. In der Nacht der Zeitumstellung auf Winterzeit gibt es die
  Stunde 02:00–03:00 zweimal – eine Schaltzeit darin kann zweimal auslösen. Schaltzeiten dorthin besser
  vermeiden.

## Hardware

NodeMCU ESP8266, CC1101-Modul für **433 MHz** (CC1101 nur an **3,3 V**, nie an 5 V), DHT11-Fühler für den
Auto-Betrieb, USB-Netzteil. Einkaufsliste, Verkabelung, Aufstellung und erster Test: **`docs/hardware.md`**.

## Einrichten

Benötigt: [PlatformIO](https://platformio.org) (Mess-Firmware) und [ESPHome](https://esphome.io)
2026.11 (Ofen-Firmware).

### 1. Funkadresse deiner Fernbedienung ermitteln

Jede Fernbedienung hat eine eigene 3-Byte-Adresse; der Ofen gehorcht nur ihr. Die Mess-Firmware liest sie
mit (sie empfängt nur und sendet erst, wenn man es ausdrücklich befiehlt):

```sh
pio run -e capture -t upload
pio device monitor               # 115200 Baud
```

Dann an der Fernbedienung eine Einstellung ändern (z. B. Lüfter). Im Monitor erscheint eine Zeile
`PAKET #1  XX XX XX .. .. .. ..  CRC ok`. Die **ersten drei Bytes** sind die Adresse.

**Gegenprobe – wichtig:** „CRC ok“ heißt nur, dass das Paket vollständig ist, nicht, von wem es kommt.
Hat ein Nachbar ein ähnliches Gerät, kann auch sein Paket ankommen. Deshalb mehrmals gezielt etwas an
der eigenen Fernbedienung ändern: Es muss jedes Mal dieselbe Adresse erscheinen, und die übrigen Bytes
müssen sich passend zur Änderung mitändern. Erst dann die Adresse übernehmen.

Die Ausgabe enthält deine Adresse: Bildschirmfotos oder Logs davon nicht öffentlich posten.
Kommt nichts an: Antenne, Abstand und Verkabelung prüfen (`docs/hardware.md`).
Den Monitor danach mit Strg+C beenden, sonst blockiert er den USB-Anschluss für Schritt 3.
(Eine eigene Adresse neu anzulernen ist theoretisch möglich, aber unerprobt: `docs/fernbedienung.md`.)

### 2. Geheimnisse eintragen

```sh
cp secrets.yaml.example secrets.yaml
```

In `secrets.yaml` drei eigene Passwörter und die Adresse aus Schritt 1 eintragen. Diese Datei nie
veröffentlichen (sie steht in `.gitignore`).

### 3. Ofen-Firmware aufspielen

```sh
esphome run ofen.yaml            # erstes Mal per USB, danach geht es per WLAN
```

Beim ersten Start öffnet der ESP den WLAN-Hotspot **„Ofen-Setup“** (Passwort: `ap_password`). Mit dem
Handy verbinden; öffnet sich die Einrichtungsseite nicht von selbst, `http://192.168.4.1/` aufrufen. Dort
das Heim-WLAN auswählen – die Zugangsdaten bleiben nur im ESP.

### 4. Erste Funktionsprobe (beaufsichtigt)

Am Ofen den Wahlschalter der Not-Bedientafel auf **REMOTE** stellen (sonst ignoriert der Ofen Funk) und
die Original-Fernbedienung stilllegen. Dann über die Seite einschalten, am Ofen beobachten, ob er startet,
und wieder ausschalten – auch das Herunterfahren am Ofen abwarten.

## Bedienung

Im Heimnetz **`http://ofen.local/login`** öffnen (am Handy als Lesezeichen speichern). Benutzer `ofen`,
Passwort `web_password`. Passwort-Manager können die Seite ausfüllen; „Auf diesem Handy merken“
speichert die Anmeldung im Browser.

- **Betriebsart:** Aus, Manuell (Stufe 1–4) oder Auto (der ESP regelt nach dem eigenen Fühler auf die
  Solltemperatur, eine Stufe pro Minute).
- **Lüfter 1 und 2:** aus, Stufe 1–5 oder auto – mindestens einer bleibt auf auto.
- **Timer:** einfache Zeitschaltuhr (Ein-Zeit mit Manuell oder Auto, Aus-Zeit). Die Uhrzeit holt der ESP
  nach dem Start aus dem Internet (SNTP). Ohne gültige Uhrzeit schaltet der Timer nicht; hat er sie einmal,
  läuft die Uhr auch ohne Internet weiter – **den Timer stoppt nur der Schalter „Timer aktiv“**. Die
  Zeitzone steht in `ofen.yaml` (`Europe/Berlin`) – außerhalb Deutschlands anpassen.
- **Verlauf:** was wann gesendet wurde und warum.

Jede Änderung wird dreimal gesendet (mindestens 3 s Abstand), danach alle 10 Minuten wiederholt.
Eine Änderung der Betriebsart wird bei Verbindungsfehlern **nicht** automatisch wiederholt – dann
erscheint ein Hinweis, und man tippt selbst noch einmal.

## Funkrecht

Gesendet wird im 433-MHz-Band für Funkanwendungen geringer Reichweite (433,05–434,79 MHz) mit 0 dBm
(1 mW am Chip) – wie die Original-Fernbedienung. Eine Sendung dauert etwa 0,5 s (Vorträger + 5 Rahmen).
Im Alltag sind das je Änderung 3 Sendungen und sonst eine alle 10 Minuten, also weit unter 1 % der Zeit.
Zusätzlich begrenzt die Firmware hart auf **300 Sendungen je Stunde** (etwa 4,3 % Belegung), auch wenn
jemand dauernd Einstellungen ändert; darüber wartet sie, bis wieder Budget frei ist. Ob für deine
Anlage eine Grenze für die Sendezeit gilt und welche, steht in der Allgemeinzuteilung. Die tatsächlich
abgestrahlte Leistung hängt auch von der Antenne ab. In Deutschland regelt das eine
Allgemeinzuteilung der [Bundesnetzagentur](https://www.bundesnetzagentur.de) (Funkanwendungen mit geringer
Reichweite, SRD). Wer das nachbaut, ist selbst dafür verantwortlich, die Regeln seines Landes einzuhalten.
Die MIT-Lizenz gilt für den Code; sie ist keine Funkzulassung.

## Aufbau des Projekts

| Pfad | Inhalt |
|---|---|
| `ofen.yaml` | ESPHome-Konfiguration der Ofen-Firmware |
| `components/mcz_ofen/` | Protokoll (`mcz_protocol.h`), Steuerlogik (`mcz_logic.h`), ESPHome-Baustein |
| `components/ofen_login/` | Login-Seite `/login` |
| `web/ofen-ui.js` | Bedienoberfläche (läuft ohne Internet) |
| `src/check/`, `src/capture/`, `src/dht/` | PlatformIO-Programme: Verkabelungstest, Mess-Firmware, Fühlertest |
| `tools/` | Python-Werkzeuge zum Auswerten von Mitschnitten, Leck-Wächter, Veröffentlichung |
| `test/host/` | Tests, die am PC laufen |
| `docs/` | Protokoll, Hardware, Fernbedienung |

## Tests

```sh
node --test test/host/*.mjs
python3 test/host/leck_test.py
for t in logic_test encode_test sende_test; do
  g++ -std=c++17 -Wall -I components/mcz_ofen test/host/$t.cpp -o /tmp/$t && /tmp/$t
done
```

## Lizenz

Eigener Code: MIT (`LICENSE`). Benutzte Bibliotheken und was das für die fertige Firmware bedeutet:
`DRITTANBIETER.md`. „MCZ“ ist eine Marke ihres Inhabers; dieses Projekt hat keine Verbindung zum Hersteller.
