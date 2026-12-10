# Reset, dann Befehle senden und alles mitlesen. Aufruf: talk.py <sek_start> "befehl:sek" ...
import serial, time, sys
s = serial.Serial('/dev/ttyUSB0', 115200, timeout=0.2)
s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False
def read_for(t):
    end = time.time() + t; b = b''
    while time.time() < end: b += s.read(4096)
    sys.stdout.write(b.decode('utf-8', 'replace')); sys.stdout.flush()
read_for(float(sys.argv[1]))
for a in sys.argv[2:]:
    cmd, t = a.rsplit(':', 1)
    print(f'\n>>> {cmd}'); s.write((cmd + '\n').encode()); read_for(float(t))
