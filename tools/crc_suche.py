"""Sucht eine CRC-16, die aus Bytes 1-5 die Bytes 6-7 erzeugt (Brute Force über
alle Polynome, Init 0000/FFFF, gespiegelt ja/nein, XorOut 0000/FFFF)."""
msgs = [bytes.fromhex(h) for h in ("AABBCCC5983B82","AABBCCD59838F1","AABBCC05982DD6",
        "AABBCCC5B09EE8","AABBCCD5B09D9B","AABBCCCEB04212","AABBCCCCB02470","AABBCC659826FC")]
def refl(x, n):
    r = 0
    for _ in range(n): r = (r << 1) | (x & 1); x >>= 1
    return r
def crc(data, poly, init, ref):
    c = init
    for b in data:
        if ref: b = refl(b, 8)
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ poly) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return refl(c, 16) if ref else c
hits = []
for start in (0, 1, 2):          # CRC evtl. erst ab Byte 2 oder 3
    for poly in range(1, 0x10000):
        for init in (0x0000, 0xFFFF):
            for ref in (False, True):
                m = msgs[0]
                c = crc(m[start:5], poly, init, ref)
                want = int.from_bytes(m[5:7], 'big')
                for xo in (0, 0xFFFF):
                    for order in ('big', 'little'):
                        w = want if order == 'big' else int.from_bytes(m[5:7], 'little')
                        if c ^ xo == w and all(
                            crc(x[start:5], poly, init, ref) ^ xo == int.from_bytes(x[5:7], order) for x in msgs):
                            hits.append((start, hex(poly), hex(init), ref, hex(xo), order))
print('Treffer:', hits or 'keine')
