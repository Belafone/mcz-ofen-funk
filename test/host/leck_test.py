"""Negativtests für tools/leckwaechter.py. Lauf: python3 -I test/host/leck_test.py
Jede Testadresse ist erfunden (12 34 56); echte Daten kommen hier nie vor."""
import os, subprocess, sys, tempfile, unittest
HIER = os.path.dirname(os.path.abspath(__file__))
WERKZEUG = os.path.join(HIER, '..', '..', 'tools')
sys.path.insert(0, WERKZEUG)
from testpakete import paket, rahmen  # noqa: E402

ADR = [0x12, 0x34, 0x56]


class Waechter(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory(); d = self.t.name
        self.ordner = os.path.join(d, 'export'); os.mkdir(self.ordner)
        self.secrets = os.path.join(d, 'secrets.yaml')
        open(self.secrets, 'w').write('web_password: "geheim123abc"\nmcz_adresse: "12 34 56"   # Test\n')
        self.privat = os.path.join(d, 'leckliste')
        open(self.privat, 'w').write('# privat\nMax Mustermann\nmax@example.org\n')
        self.datei('README.md', 'Harmloser Text mit AA BB CC und 0xAA, 0xBB, 0xCC.\n')

    def tearDown(self): self.t.cleanup()

    def datei(self, name, inhalt, modus='w'):
        p = os.path.join(self.ordner, name); os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, modus).write(inhalt); return p

    def lauf(self, *extra, secrets=None, privat=None):
        r = subprocess.run([sys.executable, '-I', os.path.join(WERKZEUG, 'leckwaechter.py'), self.ordner,
                            secrets or self.secrets, privat or self.privat, *extra], capture_output=True, text=True)
        return r.returncode

    def test_sauber(self): self.assertEqual(self.lauf(), 0)
    def test_passwort(self): self.datei('a.py', 'pw = "geheim123abc"\n'); self.assertEqual(self.lauf(), 1)
    def test_name_gross_klein(self): self.datei('a.md', 'von max mustermann\n'); self.assertEqual(self.lauf(), 1)
    def test_mail(self): self.datei('a.md', 'MAX@EXAMPLE.ORG\n'); self.assertEqual(self.lauf(), 1)
    def test_hex_leer(self): self.datei('a.md', 'Adresse 12 34 56\n'); self.assertEqual(self.lauf(), 1)
    def test_hex_zusammen(self): self.datei('a.md', 'x 123456C5B0 y\n'); self.assertEqual(self.lauf(), 1)
    def test_hex_0x(self): self.datei('a.h', '{0x12, 0x34, 0x56}\n'); self.assertEqual(self.lauf(), 1)
    def test_dezimal(self): self.datei('a.cpp', 'set_adresse(18, 52, 86);\n'); self.assertEqual(self.lauf(), 1)
    def test_bits_zusammen(self): self.datei('a.py', 's = "000100100011010001010110"\n'); self.assertEqual(self.lauf(), 1)
    def test_bits_bloecke(self):  # wie tools/bytes.py: 11-Bit-Blöcke, Leerzeichen dazwischen
        self.datei('a.py', 's = "00010010101 00110100001 01010110001"\n'); self.assertEqual(self.lauf(), 1)
    def test_funkfolge(self):
        self.datei('a.cpp', '"' + rahmen(paket(ADR, b'\x05\x98'))[:187] + '"\n'); self.assertEqual(self.lauf(), 1)
    def test_funkfolge_umgebrochen(self):
        r = rahmen(paket(ADR, b'\x05\x98')); self.datei('a.cpp', '"' + r[:40] + '"\n  "' + r[40:120] + '"\n')
        self.assertEqual(self.lauf(), 1)
    def test_funkfolge_invertiert(self):
        r = rahmen(paket(ADR, b'\x05\x98')).translate(str.maketrans('HL', 'LH')); self.datei('a.cpp', r)
        self.assertEqual(self.lauf(), 1)
    def test_binaerdatei(self): self.datei('fw.bin', b'\x00\x01\xff', 'wb'); self.assertEqual(self.lauf(), 1)
    def test_kein_utf8(self): self.datei('a.md', b'\xff\xfe kaputt', 'wb'); self.assertEqual(self.lauf(), 1)
    def test_symlink(self):
        os.symlink(self.secrets, os.path.join(self.ordner, 'link.md')); self.assertEqual(self.lauf(), 1)
    def test_nicht_in_liste(self):
        liste = os.path.join(self.t.name, 'liste'); open(liste, 'w').write('README.md\n')
        self.datei('extra.md', 'harmlos\n'); self.assertEqual(self.lauf('--liste', liste), 1)
    def test_liste_passt(self):
        liste = os.path.join(self.t.name, 'liste'); open(liste, 'w').write('# Kommentar\nREADME.md\n')
        self.assertEqual(self.lauf('--liste', liste), 0)
    def test_secrets_fehlt(self): self.assertEqual(self.lauf(secrets='/gibt/es/nicht'), 2)
    def test_privatliste_fehlt(self): self.assertEqual(self.lauf(privat='/gibt/es/nicht'), 2)
    def test_adresse_fehlt(self):
        open(self.secrets, 'w').write('web_password: "geheim123abc"\n'); self.assertEqual(self.lauf(), 2)
    def test_crc_rest(self):  # Nutzbytes + echte Prüfsumme verraten die Adresse (CRC ist umkehrbar)
        p = paket(ADR, b'\x45\xb0'); self.datei('a.cpp', f'gemessen {p[3]:02X} {p[4]:02X} {p[5]:02X} {p[6]:02X}\n')
        self.assertEqual(self.lauf(), 1)
    def test_crc_rest_0x(self):
        p = paket(ADR, b'\xc4\xb0'); self.datei('a.h', ', '.join(f'0x{b:02X}' for b in p[3:]) + '\n')
        self.assertEqual(self.lauf(), 1)
    def test_crc_platzhalter_ok(self):
        p = paket([0xAA, 0xBB, 0xCC], b'\x45\xb0'); self.datei('a.cpp', ' '.join(f'{b:02X}' for b in p[3:]) + '\n')
        self.assertEqual(self.lauf(), 0)
    def test_privat_im_dateinamen(self): self.datei('notizen-max-mustermann.md', 'harmlos\n'); self.assertEqual(self.lauf(), 1)
    def test_secrets_blockwert(self):  # mehrzeiliger YAML-Wert: nicht sicher lesbar -> Abbruch statt „sauber“
        open(self.secrets, 'a').write('wifi_password: |\n  geheim-zeile\n'); self.assertEqual(self.lauf(), 2)
    def test_crc_rest_im_7byte_beispiel(self):  # Platzhalter-Adresse, aber alte (echte) CRC hinten
        p = paket(ADR, b'\x45\xb0'); self.datei('a.md', 'AA BB CC ' + ' '.join(f'{b:02X}' for b in p[3:]) + '\n')
        self.assertEqual(self.lauf(), 1)
    def test_crc_rest_im_7byte_zusammen(self):
        p = paket(ADR, b'\x45\xb0'); self.datei('a.cpp', '"AABBCC' + p[3:].hex().upper() + '"\n')
        self.assertEqual(self.lauf(), 1)
    def test_rohpulse(self):  # Rohmitschnitt als Pulslängen kann die Adresse tragen
        self.datei('a.md', ' '.join(f'+{400 + i} -{420 + i}' for i in range(15)) + '\n'); self.assertEqual(self.lauf(), 1)
    def test_secrets_blockwert_mit_einrueckung(self):
        open(self.secrets, 'a').write('wifi_password: |2\n    geheim-zeile\n'); self.assertEqual(self.lauf(), 2)
    def test_bits_0b(self): self.datei('a.h', '{0b00010010, 0b00110100, 0b01010110}\n'); self.assertEqual(self.lauf(), 1)
    def test_secrets_kurz(self):  # kurze Passwörter würden nicht gesucht -> Abbruch statt „sauber“
        open(self.secrets, 'a').write('ota_password: "abc"\n'); self.assertEqual(self.lauf(), 2)
    def test_git_ordner_wird_ignoriert(self):
        self.datei('.git/config', 'url = 12 34 56'); self.assertEqual(self.lauf(), 0)


if __name__ == '__main__':
    unittest.main(verbosity=1)
