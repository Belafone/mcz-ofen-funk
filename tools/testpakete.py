"""Erzeugt Prüfwerte für eine beliebige Funkadresse – unabhängig vom C++-Code (eigene CRC, eigene Kodierung).
Format (aus Mitschnitten abgeleitet, siehe docs/protokoll.md):
  Paket = 7 Bytes: Adresse (3) + Zustand (2) + CRC-16/XMODEM über Bytes 1–5 (2, MSB zuerst).
  Rahmen = je Byte: Sync 'HHHL', 11 Bit Manchester (1 = HL, 0 = LH): 8 Daten MSB zuerst,
           Kennbit (nur Byte 1 = 1), gerade Parität über diese 9 Bit, Stoppbit 1; danach 'L'.
Aufruf:  python3 tools/testpakete.py "AA BB CC" C5B0 0598 …       -> Pakete (hex)
         python3 tools/testpakete.py --rahmen "AA BB CC" 0598       -> Funkfolge (H/L)"""
import sys


def crc16_xmodem(data):
    c = 0
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def adresse_aus_text(text):
    teile = text.replace(':', ' ').split()
    b = [int(x, 16) for x in teile]
    if len(b) != 3 or not all(0 <= x <= 0xFF for x in b):
        raise ValueError('Adresse: genau 3 Hex-Bytes, z. B. "AA BB CC"')
    return b


def paket(adresse, zustand):
    kopf = bytes(adresse) + bytes(zustand)
    if len(kopf) != 5:
        raise ValueError('Adresse 3 Bytes + Zustand 2 Bytes')
    return kopf + crc16_xmodem(kopf).to_bytes(2, 'big')


def rahmen(p):
    out = []
    for i, b in enumerate(p):
        kenn = 1 if i == 0 else 0
        par = (bin(b).count('1') + kenn) & 1
        bits = f'{b:08b}{kenn}{par}1'
        out.append('HHHL' + ''.join('HL' if x == '1' else 'LH' for x in bits) + 'L')
    return ''.join(out)


if __name__ == '__main__':
    args = sys.argv[1:]
    if args and args[0] == '--rahmen':
        print(rahmen(paket(adresse_aus_text(args[1]), bytes.fromhex(args[2]))))
    else:
        adr = adresse_aus_text(args[0])
        for z in args[1:]:
            print(paket(adr, bytes.fromhex(z)).hex().upper())
