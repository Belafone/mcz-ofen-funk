import re, sys, subprocess
out = subprocess.run(['python3','-I',sys.argv[1],sys.argv[2]],capture_output=True,text=True).stdout
caps = {}; cur=None
for line in out.splitlines():
    m = re.match(r'#(\d+)', line)
    if m: cur = m.group(1); caps[cur]=[]; continue
    m = re.match(r'\s+R\d+ len=\s*(\d+) ([HL]+)$', line)
    if m and int(m.group(1)) >= 185: caps[cur].append(m.group(2))
def manch(s):
    for off in (0,1):
        p = [s[i:i+2] for i in range(off, len(s)-1, 2)]
        if all(x in ('HL','LH') for x in p):
            return off, ''.join('1' if x=='HL' else '0' for x in p)
    return None, None
for no, frames in caps.items():
    # die laengste, vollstaendige Wiederholung nehmen (beginnt mit HHH)
    f = next(x for x in frames if x.startswith('HHH'))
    same = sum(1 for x in frames if x.endswith(f[-150:]))
    blocks = f.split('HHH')[1:]
    print(f'#{no}: {len(frames)} volle Wiederholungen, davon {same} identisch im Kern; {len(blocks)} Bloecke')
    for b in blocks:
        off, bits = manch(b)
        print(f'   {b:28s} manch(off={off}) {bits}')
