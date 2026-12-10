#!/usr/bin/env bash
# Baut die öffentliche Fassung in einem eigenen Git-Repo. Lädt NICHTS hoch (das macht tools/hochladen.sh).
# Aufruf: tools/veroeffentlichen.sh "Commit-Text"
set -euo pipefail
QUELLE="$(cd "$(dirname "$0")/.." && pwd)"
ZIEL="${OFEN_EXPORT:-$HOME/Projekte/mcz-ofen-funk-public}"
PRIVAT="${OFEN_LECKLISTE:-$HOME/.config/ofen-leckliste}"
NAME="Belaf0n"; MAIL="158607215+Belafone@users.noreply.github.com"
TEXT="${1:?Commit-Text fehlt}"
LISTE="$QUELLE/veroeffentlichen.liste"
mapfile -t DATEIEN < <(grep -v '^[[:space:]]*#' "$LISTE" | sed '/^[[:space:]]*$/d')

# 1. Quelle: jede Datei vorhanden, echte Datei, eingecheckt (keine halbfertigen Stände veröffentlichen)
for f in "${DATEIEN[@]}"; do
  [[ -f "$QUELLE/$f" && ! -L "$QUELLE/$f" ]] || { echo "FEHLT oder keine normale Datei: $f"; exit 1; }
done
[[ -z "$(git -C "$QUELLE" status --porcelain -- "${DATEIEN[@]}")" ]] || { echo "Nicht eingecheckte Änderungen in Listendateien."; exit 1; }

# 2. Exportordner leeren (außer .git) und genau die Liste kopieren
mkdir -p "$ZIEL"; [[ -d "$ZIEL/.git" ]] || git -C "$ZIEL" init -q -b main
find "$ZIEL" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
for f in "${DATEIEN[@]}"; do mkdir -p "$ZIEL/$(dirname "$f")"; cp -p "$QUELLE/$f" "$ZIEL/$f"; done

# 3. Leck-Wächter (Exit != 0 bricht wegen set -e ab)
python3 -I "$QUELLE/tools/leckwaechter.py" "$ZIEL" "$QUELLE/secrets.yaml" "$PRIVAT" --liste "$LISTE"

# 4. Tests in einer Wegwerf-Kopie (nichts landet im Exportordner)
B="$(mktemp -d)"; trap 'rm -rf "$B"' EXIT
cp -r "$ZIEL"/. "$B"; rm -rf "$B/.git"
( cd "$B"
  node --test test/host/*.mjs >/dev/null
  python3 -I test/host/leck_test.py 2>/dev/null
  for t in logic_test encode_test sende_test; do g++ -std=c++17 -Wall -I components/mcz_ofen "test/host/$t.cpp" -o "$B/$t" && "$B/$t" >/dev/null; done
  cp secrets.yaml.example secrets.yaml
  sed -i 's/^mcz_adresse: .*/mcz_adresse: "01 02 03"/' secrets.yaml   # Platzhalter wird abgelehnt; nur Probebau
  esphome compile ofen.yaml > "$B/esphome.log" 2>&1 || { tail -20 "$B/esphome.log"; exit 1; } )
echo "Tests + Firmware-Bau (mit Beispiel-Geheimnissen) grün."

# 5. Noch einmal der Wächter (falls Tests etwas erzeugt hätten), dann Commit mit anonymer Identität
python3 -I "$QUELLE/tools/leckwaechter.py" "$ZIEL" "$QUELLE/secrets.yaml" "$PRIVAT" --liste "$LISTE" >/dev/null
git -C "$ZIEL" add -- "${DATEIEN[@]}"; git -C "$ZIEL" add -u
if git -C "$ZIEL" diff --cached --quiet; then echo "Keine Änderung gegenüber der letzten Fassung."; exit 0; fi
git -C "$ZIEL" -c user.name="$NAME" -c user.email="$MAIL" commit -q -m "$TEXT"
git -C "$ZIEL" show --stat --format='%h %an <%ae>%n%s' HEAD
git -C "$ZIEL" show HEAD > "$ZIEL.letzter.diff"
echo "Vollständiger Unterschied: $ZIEL.letzter.diff   – hochladen erst nach Sichtprüfung: tools/hochladen.sh --ja"
