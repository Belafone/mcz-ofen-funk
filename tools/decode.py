"""Dekodiert alle Mitschnitte einer Logdatei zu Bytes.
Annahmen (aus Mitschnitten vom 20.11. abgeleitet, nicht vom Hersteller):
  T=421 µs, Manchester (HL=1), Block = Sync 3T HIGH + 11 Bit
  (8 Daten MSB zuerst + Kennbit + gerade Parität über 9 Bit + Stopp)."""
import re, sys
from collections import Counter
T = 421
def clean(v, minlen=150):
    out = []
    for d in v:
        if out and (abs(d) < minlen or (d > 0) == (out[-1] > 0)):
            s = 1 if out[-1] > 0 else -1
            out[-1] = s * (abs(out[-1]) + abs(d))
        else:
            out.append(d)
    return out
def frames_of(v):
    fr, cur = [], []
    for d in v:
        if d < -2000 or abs(d) > 5000:
            if cur: fr.append(cur); cur = []
            continue
        cur.append(d)
    if cur: fr.append(cur)
    return [''.join(('H' if d > 0 else 'L') * max(1, round(abs(d)/T)) for d in f) for f in fr]
def decode_frame(s):
    blocks = s.split('HHH')[1:]
    out = []
    for b in blocks:
        p = [b[i:i+2] for i in range(1, len(b)-1, 2)]
        if not all(x in ('HL', 'LH') for x in p): return None
        bits = ''.join('1' if x == 'HL' else '0' for x in p)
        if len(bits) < 10: return None
        par_ok = str(bits[:9].count('1') % 2) == bits[9]
        out.append((int(bits[:8], 2), bits[8], par_ok))
    return out
txt = open(sys.argv[1], encoding='utf-8', errors='replace').read()
for no, rssi, body in re.findall(r'=== MITSCHNITT #(\d+)[^\n]*RSSI max ([-\d.]+)[^\n]*\n(.*?)\n--- ', txt, re.S):
    v = clean([int(x) for x in re.findall(r'[+-]\d+', body)])
    dec = [decode_frame(f) for f in frames_of(v) if f.startswith('HHH') and len(f) >= 180]
    dec = [d for d in dec if d and len(d) == 7]
    if not dec:
        print(f'#{no:>2}  nicht dekodierbar'); continue
    key = Counter(tuple(b for b, _, _ in d) for d in dec)
    best, n = key.most_common(1)[0]
    par = all(p for d in dec for _, _, p in d)
    print(f'#{no:>2}  ' + ' '.join(f'{b:02X}' for b in best) + f'   {n}/{len(dec)} Wdh. gleich, Parität {"ok" if par else "FEHLER"}')
