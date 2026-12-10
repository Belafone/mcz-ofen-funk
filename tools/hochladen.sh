#!/usr/bin/env bash
# Lädt die Fassung aus dem Export-Repo hoch – erst nach erneuter Prüfung ALLER Commits, die main enthält.
# Geprüft wird, was Git wirklich überträgt: jede Datei jedes Commits direkt aus der Git-Datenbank
# (nicht über git archive, das Dateien per export-ignore auslassen kann), dazu Autor und Commit-Text.
# Aufruf: tools/hochladen.sh --ja
#         OFEN_ERSETZE=<sha> tools/hochladen.sh --ja   ersetzt einmalig einen fremden Stand auf GitHub (z. B. die
#         automatische README beim Anlegen) – aber nur, wenn dort noch genau <sha> liegt (--force-with-lease).
set -euo pipefail
[[ "${1:-}" == "--ja" ]] || { echo "Erst den Unterschied ansehen, dann: tools/hochladen.sh --ja"; exit 1; }
QUELLE="$(cd "$(dirname "$0")/.." && pwd)"
ZIEL="${OFEN_EXPORT:-$HOME/Projekte/mcz-ofen-funk-public}"
PRIVAT="${OFEN_LECKLISTE:-$HOME/.config/ofen-leckliste}"
LISTE="$QUELLE/veroeffentlichen.liste"
WER="Belaf0n <158607215+Belafone@users.noreply.github.com>"
export GIT_NO_REPLACE_OBJECTS=1                       # Ersatzobjekte (git replace) nie berücksichtigen
git -C "$ZIEL" remote get-url origin >/dev/null || { echo "Kein origin im Export-Repo."; exit 1; }
[[ ! -e "$(git -C "$ZIEL" rev-parse --git-path shallow)" && ! -e "$(git -C "$ZIEL" rev-parse --git-path info/grafts)" ]] \
  || { echo "Export-Repo ist verkürzt (shallow/grafts) – Prüfung sähe nicht alles. Abbruch."; exit 1; }
[[ -z "$(git -C "$ZIEL" for-each-ref refs/replace)" ]] || { echo "Ersatzobjekte (refs/replace) vorhanden – Abbruch."; exit 1; }
SHA="$(git -C "$ZIEL" rev-parse main)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
COMMITS="$(git -C "$ZIEL" rev-list "$SHA")"           # eigene Zeile: ein Fehler bricht hier ab (set -e)
for c in $COMMITS; do                                  # alle Vorfahren – auch wenn GitHub schon welche hat
  # Nur die Kopfzeilen tree/parent/author/committer erlaubt – keine Signatur (gpgsig verrät den Schlüssel)
  if git -C "$ZIEL" cat-file commit "$c" | sed '/^$/q' | grep -v -E '^(tree|parent|author|committer) |^$' | grep -q .; then
    echo "Commit $c hat zusätzliche Kopfzeilen (z. B. Signatur) – Abbruch."; exit 1
  fi
  [[ "$(git -C "$ZIEL" log -1 --format='%an <%ae>|%cn <%ce>' "$c")" == "$WER|$WER" ]] \
    || { echo "Commit $c hat eine andere Identität – Abbruch."; exit 1; }
  rm -rf "$T/baum" "$T/text"; mkdir "$T/baum" "$T/text"
  git -C "$ZIEL" ls-tree -r -z --full-tree "$c" > "$T/liste"   # eigene Zeile: Fehler brechen ab
  while IFS= read -r -d '' zeile; do                    # -z: auch ungewöhnliche Dateinamen roh
    kopf="${zeile%%$'\t'*}"; pfad="${zeile#*$'\t'}"
    read -r modus art obj <<< "$kopf"
    [[ "$art" == blob && ( "$modus" == 100644 || "$modus" == 100755 ) ]] \
      || { echo "Commit $c: $pfad ist keine normale Datei ($modus $art) – Abbruch."; exit 1; }
    mkdir -p "$T/baum/$(dirname "$pfad")"
    git -C "$ZIEL" cat-file blob "$obj" > "$T/baum/$pfad"
  done < "$T/liste"
  python3 -I "$QUELLE/tools/leckwaechter.py" "$T/baum" "$QUELLE/secrets.yaml" "$PRIVAT" --liste "$LISTE" >/dev/null \
    || { echo "Leck-Wächter schlägt bei Commit $c an – Abbruch."; exit 1; }
  git -C "$ZIEL" log -1 --format=%B "$c" > "$T/text/commit.md"
  python3 -I "$QUELLE/tools/leckwaechter.py" "$T/text" "$QUELLE/secrets.yaml" "$PRIVAT" >/dev/null \
    || { echo "Leck-Wächter schlägt beim Commit-Text von $c an – Abbruch."; exit 1; }
done
[[ "$(git -C "$ZIEL" rev-parse main)" == "$SHA" ]] || { echo "main hat sich während der Prüfung geändert – Abbruch."; exit 1; }
if [[ -n "${OFEN_ERSETZE:-}" ]]; then
  [[ "$OFEN_ERSETZE" =~ ^[0-9a-f]{40}$ ]] || { echo "OFEN_ERSETZE braucht die volle Commit-Kennung (40 Zeichen)."; exit 1; }
  git -C "$ZIEL" push --no-tags --no-follow-tags --force-with-lease="refs/heads/main:$OFEN_ERSETZE" origin "$SHA:refs/heads/main"
else
  git -C "$ZIEL" push --no-tags --no-follow-tags origin "$SHA:refs/heads/main"
fi
echo "Hochgeladen: $SHA"
