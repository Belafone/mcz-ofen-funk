// Reine Logik der Login-Seite /login (ohne DOM). Im Browser als globales OfenLogin,
// in Node per module.exports testbar (test/host/login_test.mjs).
const OfenLogin = {
  // Fester Schlüssel im localStorage – nicht umbenennen, sonst ist „gemerkt“ nach einem Update weg.
  SCHLUESSEL: 'ofen-login',

  // Basic-Auth wie curl -u: Base64 von "name:passwort", als UTF-8 (btoa kann nur Latin-1).
  basicHeader(name, pw) {
    let s = '';
    for (const b of new TextEncoder().encode(name + ':' + pw)) s += String.fromCharCode(b);
    return 'Basic ' + btoa(s);
  },

  // Adresse mit Zugangsdaten: Chrome merkt sich die Anmeldung beim Öffnen dieser Adresse.
  zielAdresse(name, pw, host) {
    return 'http://' + encodeURIComponent(name) + ':' + encodeURIComponent(pw) + '@' + host + '/';
  },

  // Seitenspeicher (localStorage) kann gesperrt, voll oder gar nicht greifbar (null) sein, z. B. wenn
  // Cookies für die Seite blockiert sind. Das darf eine gültige Anmeldung nie blockieren → nie werfen.
  merke(speicher, name, pw) {
    try { speicher.setItem(this.SCHLUESSEL, JSON.stringify({ name, pw })); return true; } catch (_) { return false; }
  },
  // true = gelöscht (oder war nichts da), false = Speicher gesperrt → Gemerktes kann noch da sein.
  vergiss(speicher) {
    try { speicher.removeItem(this.SCHLUESSEL); return true; } catch (_) { return false; }
  },
  gemerkt(speicher) {
    try {
      const g = JSON.parse(speicher.getItem(this.SCHLUESSEL));
      return g && g.name && g.pw ? { name: g.name, pw: g.pw } : null;
    } catch (_) { return null; }
  },

  // Antwort des Prüfpunkts deuten. Jede andere Antwort heißt „ESP erreichbar, aber Fehler“;
  // „offline“ (gar keine Antwort) setzt die Seite selbst, wenn fetch wirft.
  bewerte(status) {
    if (status === 200) return 'ok';
    if (status === 401) return 'falsch';
    return 'fehler';
  },
};
if (typeof module !== 'undefined') module.exports = OfenLogin;
