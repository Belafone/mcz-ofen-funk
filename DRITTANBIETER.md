# Fremde Software

Dieses Projekt enthält nur eigenen Quelltext (Lizenz: MIT, siehe `LICENSE`). Beim Bauen werden diese
Pakete heruntergeladen und mit eingebaut:

| Paket | Version | Lizenz | Wofür |
|---|---|---|---|
| ESPHome | 2026.11.0 | Python-Teil MIT, C++-Teil GPLv3 | Ofen-Firmware (`ofen.yaml`) |
| Arduino-Kern für ESP8266 | über PlatformIO | LGPL-2.1 | Grundlage beider Firmwares |
| PlatformIO-Plattform espressif8266 | über PlatformIO | Apache-2.0 | Bauen und Flashen |
| RadioLib | 8.0.0 | MIT | Mess-Firmware (`src/capture/`) |
| Adafruit DHT sensor library | 1.4.6 | MIT | Sensortest (`src/dht/`) |
| Adafruit Unified Sensor | 1.1.14 | Apache-2.0 | Sensortest (`src/dht/`) |

**Fertige Firmware:** Eine gebaute Ofen-Firmware enthält den C++-Teil von ESPHome und fällt damit als
Ganzes unter die GPLv3. Deshalb liegen hier keine Firmware-Dateien, nur Quelltext – jeder baut sich
seine Firmware selbst (sie enthält ohnehin die eigenen Passwörter und die eigene Funkadresse).

„MCZ“ ist eine Marke ihres Inhabers. Dieses Projekt hat keine Verbindung zum Hersteller.
