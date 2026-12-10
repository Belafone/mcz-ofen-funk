// test/host/login_test.mjs – Logik der Login-Seite (components/ofen_login/login.js)
// Lauf: node --test test/host/login_test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

const L = createRequire(import.meta.url)('../../components/ofen_login/login.js');

test('basicHeader entspricht curl -u (Base64 von name:pw)', () => {
  assert.equal(L.basicHeader('ofen', 'geheim'), 'Basic ' + Buffer.from('ofen:geheim').toString('base64'));
});

test('basicHeader kodiert Umlaute als UTF-8 (btoa allein würde werfen)', () => {
  assert.equal(L.basicHeader('ofen', 'größe'), 'Basic ' + Buffer.from('ofen:größe', 'utf8').toString('base64'));
});

test('zielAdresse setzt Zugangsdaten vor den Host', () => {
  assert.equal(L.zielAdresse('ofen', 'abc123', 'ofen.local'), 'http://ofen:abc123@ofen.local/');
});

test('zielAdresse kodiert Zeichen, die die Adresse zerbrechen würden', () => {
  assert.equal(L.zielAdresse('ofen', 'a@b:c/d#e', 'ofen.local'), 'http://ofen:a%40b%3Ac%2Fd%23e@ofen.local/');
});

test('zielAdresse behält einen Port im Host', () => {
  assert.equal(L.zielAdresse('ofen', 'x', '192.168.1.50:80'), 'http://ofen:x@192.168.1.50:80/');
});

test('bewerte: 200 = ok, 401 = falsch, andere Antwort = fehler (ESP erreichbar!)', () => {
  assert.equal(L.bewerte(200), 'ok');
  assert.equal(L.bewerte(401), 'falsch');
  // Gutachten Mistral 09.12., Befund 4: 403/404/500 heißt „ESP antwortet“, nicht „nicht erreichbar“.
  // „offline“ setzt nur pruefe() selbst, wenn fetch gar keine Antwort bekommt.
  for (const s of [403, 404, 500, 503]) assert.equal(L.bewerte(s), 'fehler', `Status ${s}`);
});

test('Speicher-Schlüssel ist fest (sonst verliert ein Update das Gemerkte)', () => {
  assert.equal(L.SCHLUESSEL, 'ofen-login');
});

// --- Seitenspeicher (Gutachten 09.12., Befund 2): gesperrt/voll darf die Anmeldung nie blockieren ---
const speicherAus = (m = new Map()) => ({
  getItem: k => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, v), removeItem: k => m.delete(k),
});
const speicherKaputt = {
  getItem() { throw new Error('SecurityError'); }, setItem() { throw new Error('QuotaExceededError'); },
  removeItem() { throw new Error('SecurityError'); },
};

test('merke + gemerkt: Rundreise', () => {
  const s = speicherAus();
  assert.equal(L.merke(s, 'ofen', 'pw1'), true);
  assert.deepEqual(L.gemerkt(s), { name: 'ofen', pw: 'pw1' });
});

test('vergiss löscht das Gemerkte', () => {
  const s = speicherAus(); L.merke(s, 'ofen', 'pw1'); L.vergiss(s);
  assert.equal(L.gemerkt(s), null);
});

test('gesperrter Speicher: merke meldet false statt zu werfen, gemerkt null, vergiss still', () => {
  assert.equal(L.merke(speicherKaputt, 'ofen', 'pw1'), false);
  assert.equal(L.gemerkt(speicherKaputt), null);
  assert.doesNotThrow(() => L.vergiss(speicherKaputt));
});

test('kein Speicher (null, z. B. Zugriff verweigert) verhält sich wie gesperrt', () => {
  assert.equal(L.merke(null, 'ofen', 'pw1'), false);
  assert.equal(L.gemerkt(null), null);
  assert.doesNotThrow(() => L.vergiss(null));
});

test('gemerkt: Müll oder unvollständige Einträge zählen als nicht gemerkt', () => {
  for (const roh of ['kein json', '{}', '{"name":"ofen"}', '{"pw":"x"}', 'null']) {
    const s = speicherAus(new Map([[L.SCHLUESSEL, roh]]));
    assert.equal(L.gemerkt(s), null, roh);
  }
});

test('vergiss meldet, ob gelöscht werden konnte (Gutachten Astra, Befund 3)', () => {
  const s = speicherAus(); L.merke(s, 'ofen', 'pw1');
  assert.equal(L.vergiss(s), true);
  assert.equal(L.vergiss(speicherKaputt), false);
  assert.equal(L.vergiss(null), false);
});
