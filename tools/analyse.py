import re, sys
T = 421  # Grundeinheit µs (aus Clustern ~419/838/1260)
txt = open(sys.argv[1], encoding='utf-8', errors='replace').read()
caps = re.findall(r'=== MITSCHNITT #(\d+)[^\n]*RSSI max ([-\d.]+)[^\n]*\n(.*?)\n--- ', txt, re.S)
def parse(body):
    return [int(x) for x in re.findall(r'[+-]\d+', body)]
def clean(v, minlen=150):
    # Glitches (<minlen) dem Vorgänger zuschlagen, gleiche Pegel zusammenfassen
    out = []
    for d in v:
        if out and (abs(d) < minlen or (d > 0) == (out[-1] > 0)):
            s = 1 if out[-1] > 0 else -1
            out[-1] = s * (abs(out[-1]) + abs(d))
        else:
            out.append(d)
    return out
res = {}
for no, rssi, body in caps:
    if float(rssi) < -50: continue
    v = clean(parse(body))
    # Rahmen: getrennt durch LOW > 2000 µs
    frames, cur = [], []
    for d in v:
        if d < -2000:
            if cur: frames.append(cur); cur = []
            continue
        if abs(d) > 5000: continue
        cur.append(d)
    if cur: frames.append(cur)
    sym = []
    for f in frames:
        s = ''.join(('H' if d > 0 else 'L') * max(1, round(abs(d) / T)) for d in f)
        bad = [d for d in f if abs(abs(d) - round(abs(d)/T)*T) > 0.25*T]
        sym.append((s, bad))
    res[no] = sym
    print(f'#{no} RSSI {rssi}: {len(frames)} Rahmen; lange Pulse vorn: {[d for d in v if abs(d)>5000][:3]}')
    for i, (s, bad) in enumerate(sym):
        print(f'  R{i:02d} len={len(s):3d} {s}' + (f'  UNSAUBER:{bad}' if bad else ''))
