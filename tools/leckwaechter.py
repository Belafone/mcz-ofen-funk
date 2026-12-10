"""Leck-Wächter: sucht in einem Ordner nach allem, was nie veröffentlicht werden darf.
Aufruf: python3 -I tools/leckwaechter.py <ordner> <secrets.yaml> <private-liste> [--liste veroeffentlichen.liste]
Exit 0 = sauber, 1 = Fund(e), 2 = eigener Fehler (gilt NIE als sauber).
Nach einem Passwortwechsel die ALTEN Werte in die private Liste aufnehmen – sonst erkennt der Wächter sie
in älteren Commits nicht mehr.
Gesucht wird nach: Werten aus secrets.yaml (mehrzeilige/leere Werte = Abbruch), Zeilen der privaten Liste (Name, Mail, Pfade; Groß/klein egal),
der Funkadresse in allen Darstellungen (hex, 0x-Liste, dezimal, Bits, 11-Bit-Blöcke, Funkfolge H/L auch
invertiert und über Zeilen verteilt) und Prüfsummen, die zur echten Adresse passen.
Private Einträge werden auch in Dateinamen gesucht. Außerdem: Symlinks, Binär-/Nicht-UTF-8-Dateien, Dateien außerhalb
der Liste. Der Ordner .git wird übersprungen. Fundstellen werden ohne den gefundenen Wert gemeldet."""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from testpakete import adresse_aus_text, crc16_xmodem, paket, rahmen  # noqa: E402

ENDUNGEN = {'.cpp', '.h', '.py', '.js', '.mjs', '.html', '.yaml', '.ini', '.md', '.sh', '.liste', '.example', ''}


def lies_secrets(pfad):
    werte, adresse = [], None
    for zeile in open(pfad, encoding='utf-8'):
        m = re.match(r'^([A-Za-z0-9_]+):\s*(.*?)(\s+#.*)?$', zeile.rstrip('\n'))
        if not m:
            continue
        schluessel, wert = m.group(1), m.group(2).strip().strip('"\'')
        if wert == '' or wert[0] in '|>':   # leer oder mehrzeilig (auch |2, >-): nicht sicher lesbar
            raise ValueError(f'{schluessel}: leerer oder mehrzeiliger Wert in secrets.yaml')
        if schluessel == 'mcz_adresse':
            adresse = adresse_aus_text(wert)
        elif len(wert) < 8:   # kurze Werte ließen sich nicht sinnvoll suchen (und sind als Passwort zu schwach)
            raise ValueError(f'{schluessel}: Wert kürzer als 8 Zeichen – bitte längeres Geheimnis')
        else:
            werte.append(wert)
    if adresse is None:
        raise ValueError('mcz_adresse fehlt in secrets.yaml')
    return werte, adresse


def lies_privat(pfad):
    return [z.strip() for z in open(pfad, encoding='utf-8') if z.strip() and not z.lstrip().startswith('#')]


def adress_muster(a):
    h = [f'{b:02x}' for b in a]
    bits = [f'{b:08b}' for b in a]
    trenn = r'[^0-9a-f]{0,6}'                       # Leerzeichen, Doppelpunkt, ", 0x" …
    bit_trenn = r'[01]{0,3}[\s,_\'"+]*(?:0b)?'        # nichts, Leerzeichen, Rest eines 11-Bit-Blocks, 0b-Präfix
    muster = [
        ('Adresse (hex)', re.compile(r'(?<![0-9a-f])(0x)?' + trenn.join(['(0x)?' + x for x in h])[5:], re.I)),
        ('Adresse (dezimal)', re.compile(r'\b' + r'\D{1,4}'.join(str(b) for b in a) + r'\b')),
        ('Adresse (Bits)', re.compile(bit_trenn.join(bits))),
    ]
    kopf = rahmen(paket(a, b'\x00\x00'))[:3 * 27]  # die ersten 3 Blöcke hängen nur von der Adresse ab
    return muster, [kopf, kopf.translate(str.maketrans('HL', 'LH'))]


BYTE_LAUF = re.compile(r'(?<![0-9a-z])(?:(?:0x)?[0-9a-f]{2}[\s,:]*){4,}', re.I)   # ≥ 4 Bytes am Stück
PULSE = re.compile(r'(?:[+-]\d{2,6}[\s,]+){20,}')                               # Rohmitschnitt als Pulslängen


def crc_reste(text, a):
    """Je 4 aufeinanderfolgende Bytes „Nutzbyte Nutzbyte CRC CRC“, deren CRC zur echten Adresse passt – in
    jedem Fenster, auch mitten in längeren Folgen. Die CRC ist umkehrbar: Schon solche Reste verraten
    viel über die Adresse."""
    n = 0
    for m in BYTE_LAUF.finditer(text):
        lauf = re.sub(r'0x', '', m.group(0), flags=re.I)
        teile = re.split(r'[\s,:]+', lauf.strip())
        hexfolge = ''.join(teile) if all(len(x) % 2 == 0 for x in teile) else ''
        b = [int(hexfolge[i:i + 2], 16) for i in range(0, len(hexfolge), 2)]
        for i in range(len(b) - 3):
            if crc16_xmodem(bytes(a) + bytes(b[i:i + 2])) == (b[i + 2] << 8 | b[i + 3]):
                n += 1
    return n


def pruefe(ordner, secrets, privat, liste=None):
    werte, adresse = lies_secrets(secrets)
    private = lies_privat(privat)
    muster, funk = adress_muster(adresse)
    erlaubt = None
    if liste:
        erlaubt = {z.strip() for z in open(liste, encoding='utf-8') if z.strip() and not z.lstrip().startswith('#')}
    funde = []
    for wurzel, ordner_namen, dateien in os.walk(ordner):
        ordner_namen[:] = [d for d in ordner_namen if d != '.git']
        for name in dateien:
            pfad = os.path.join(wurzel, name)
            rel = os.path.relpath(pfad, ordner)
            ohne = lambda s: re.sub(r'[\s_.\-]', '', s.lower())   # „Max Mustermann“ = „max-mustermann“
            funde += [f'{rel}: Eintrag der privaten Liste im Dateinamen' for p in private if ohne(p) in ohne(rel)]
            if os.path.islink(pfad):
                funde.append(f'{rel}: Symlink'); continue
            if erlaubt is not None and rel not in erlaubt:
                funde.append(f'{rel}: nicht in der Dateiliste'); continue
            if os.path.splitext(name)[1] not in ENDUNGEN and name != 'LICENSE':
                funde.append(f'{rel}: Dateityp nicht erlaubt'); continue
            try:
                text = open(pfad, encoding='utf-8').read()
            except UnicodeDecodeError:
                funde.append(f'{rel}: keine UTF-8-Textdatei'); continue
            klein = text.lower()
            funde += [f'{rel}: Wert aus secrets.yaml' for w in werte if w in text]
            funde += [f'{rel}: Eintrag der privaten Liste' for p in private if p.lower() in klein]
            funde += [f'{rel}: {art}' for art, m in muster if m.search(text)]
            if crc_reste(text, adresse):
                funde.append(f'{rel}: Prüfsumme passt zur echten Adresse (Adresse rückrechenbar)')
            if PULSE.search(text):
                funde.append(f'{rel}: sieht aus wie ein Rohmitschnitt (Pulslängen) – kann die Adresse tragen')
            nur_hl = re.sub(r'[^HL]', '', text)
            funde += [f'{rel}: Adresse (Funkfolge)' for f in funk if f in nur_hl]
    return funde


def main(argv):
    if len(argv) not in (3, 5) or (len(argv) == 5 and argv[3] != '--liste'):
        print(__doc__); return 2
    try:
        funde = pruefe(argv[0], argv[1], argv[2], argv[4] if len(argv) == 5 else None)
    except Exception as e:  # jeder eigene Fehler ist ein Abbruch, nie „sauber“
        print(f'LECK-WÄCHTER FEHLER: {type(e).__name__}: {e}'); return 2
    for f in funde:
        print('FUND', f)
    print('sauber' if not funde else f'{len(funde)} Fund(e) – NICHT veröffentlichen')
    return 1 if funde else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
