# Die Original-Fernbedienung (Comfort-Air-Reihe)

Kurze Zusammenfassung in eigenen Worten, soweit sie für dieses Projekt wichtig ist. Maßgeblich ist die
Bedienungsanleitung deines Ofens – du bekommst sie beim Hersteller MCZ bzw. deinem Händler.
Getestet wurde nur an einem Nima Air.

## Funk
- Laut Anleitung 434,5 MHz; gemessen: Spitze bei 434,45–434,50 MHz, Modulation OOK (an/aus).
- Kein Rückkanal: Der Ofen bestätigt nichts. Die Fernbedienung zeigt deshalb nur an, was sie zuletzt
  gesendet hat – genau wie die Ofen-Seite dieses Projekts.
- Die Fernbedienung ist zugleich Raumthermostat: Im Auto-Betrieb misst sie die Temperatur und sendet
  die nötige Leistungsstufe. Den Sollwert selbst sendet sie nicht.

## Bedienung (vereinfacht)
- **An/Aus:** eigene Taste, länger gedrückt halten.
- **Betriebsart:** wechselt reihum zwischen Manuell, Auto, Timer und Eco.
- **Werte:** Flammenleistung 1–5 und die Lüfter (aus, Stufen, auto) werden über Auswahl- und
  Wertetaste eingestellt; jede Änderung schickt sofort ein Funkpaket.

Dieses Projekt sendet nur Manuell und Aus. Auto regelt der ESP selbst (mit eigenem Fühler) und hat eine
eigene einfache Zeitschaltuhr; Timer und Eco der Fernbedienung werden nicht nachgebildet.

## Anlernen einer Fernbedienung
Jede Fernbedienung hat eine eigene 3-Byte-Adresse. Der Ofen gehorcht nur der Adresse, die er zuletzt
gelernt hat. Grob läuft das Anlernen so (genaue Schritte: Anleitung):

1. Am Ofen den Wahlschalter der Not-Bedientafel auf REMOTE stellen.
2. Die versenkte Lerntaste am Ofen drücken (z. B. mit einem Zahnstocher), bis „---“ blinkt.
3. An der Fernbedienung An/Aus drücken. Der Ofen piept und kennt ab jetzt diese Adresse.

Für dieses Projekt:
- **Adresse der eigenen Fernbedienung übernehmen** (erprobt, siehe README): Mit der
  Mess-Firmware ein Paket der Fernbedienung mitschneiden, die ersten drei Bytes ablesen und in
  `secrets.yaml` als `mcz_adresse` eintragen. Fernbedienung und ESP funktionieren dann beide.
- **Neue Adresse anlernen (unerprobt, nur für Erfahrene):** eine frei gewählte Adresse eintragen und den Ofen wie oben anlernen, wobei
  statt der Fernbedienung der ESP sendet. Dann gehorcht der Ofen nur noch dem ESP – die
  Fernbedienung muss danach neu angelernt werden, falls man sie wieder nutzen will. Offen ist, welche
  Aktion auf der Seite den Tastendruck beim Anlernen zuverlässig ersetzt – dieser Weg ist nicht erprobt.
