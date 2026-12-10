// test/host/login_seite_test.mjs – führt die ECHTE Login-Seite (login.html + login.js) in Node aus,
// mit nachgebautem DOM, fetch, location und Seitenspeicher. Lauf: node --test test/host/login_seite_test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

const DIR = new URL('../../components/ofen_login/', import.meta.url);
const HTML = fs.readFileSync(new URL('login.html', DIR), 'utf8');
const JS = fs.readFileSync(new URL('login.js', DIR), 'utf8');
const GLUE = [...HTML.matchAll(/<script>([\s\S]*?)<\/script>/g)][1][1];

// Lädt die Seite. speicher: Objekt oder 'wirft' (schon der Zugriff auf localStorage wirft).
async function seite({ speicher, status = 200, suche = '', fetch: eigenesFetch }) {
  const el = () => ({ value: '', textContent: '', checked: true, disabled: false, classList: { toggle() {} } });
  const E = { '#f': el(), '#n': { ...el(), value: 'ofen' }, '#p': { ...el(), value: 'richtig' }, '#m': el(), '#b': el(), '#msg': el(), '#v': { href: '/login?vergessen' } };
  const welt = { ziel: null, E };
  const g = globalThis;
  g.document = { querySelector: s => E[s] };
  g.location = { origin: 'http://ofen.local', host: 'ofen.local', search: suche, replace: u => { welt.ziel = u; } };
  g.history = { replaceState() {} };
  g.fetch = eigenesFetch || (async () => ({ status }));
  delete g.localStorage;
  if (speicher === 'wirft') Object.defineProperty(g, 'localStorage', { configurable: true, get() { throw new Error('SecurityError'); } });
  else g.localStorage = speicher;
  new Function(JS + '\n' + GLUE)();
  await new Promise(r => setTimeout(r, 0));   // Start-Ablauf (gemerkt?) abwarten
  return welt;
}
const absenden = w => w.E['#f'].onsubmit({ preventDefault() {} });
const kaputt = { getItem() { throw new Error('x'); }, setItem() { throw new Error('QuotaExceededError'); }, removeItem() { throw new Error('x'); } };
const map = () => { const m = new Map(); return { m, getItem: k => m.get(k) ?? null, setItem: (k, v) => m.set(k, v), removeItem: k => m.delete(k) }; };

test('Befund 2: Speicher wirft beim Merken → trotzdem weitergeleitet', async () => {
  const w = await seite({ speicher: kaputt });
  await absenden(w);
  assert.equal(w.ziel, 'http://ofen:richtig@ofen.local/');
});

test('Befund 2: schon der Zugriff auf localStorage wirft → trotzdem weitergeleitet', async () => {
  const w = await seite({ speicher: 'wirft' });
  await absenden(w);
  assert.equal(w.ziel, 'http://ofen:richtig@ofen.local/');
});

test('Häkchen aus, Speicher wirft beim Löschen → trotzdem weitergeleitet', async () => {
  const w = await seite({ speicher: kaputt });
  w.E['#m'].checked = false;
  await absenden(w);
  assert.equal(w.ziel, 'http://ofen:richtig@ofen.local/');
});

test('falsches Passwort → keine Weiterleitung, nichts gemerkt, Meldung', async () => {
  const s = map();
  const w = await seite({ speicher: s, status: 401 });
  await absenden(w);
  assert.equal(w.ziel, null);
  assert.equal(s.m.size, 0);
  assert.match(w.E['#msg'].textContent, /falsch/);
});

test('gemerkt + gültig → springt beim Öffnen ohne Tippen weiter', async () => {
  const s = map(); s.setItem('ofen-login', JSON.stringify({ name: 'ofen', pw: 'alt' }));
  const w = await seite({ speicher: s });
  assert.equal(w.ziel, 'http://ofen:alt@ofen.local/');
});

test('gemerkt, aber Passwort geändert (401) → Gemerktes gelöscht, keine Weiterleitung', async () => {
  const s = map(); s.setItem('ofen-login', JSON.stringify({ name: 'ofen', pw: 'alt' }));
  const w = await seite({ speicher: s, status: 401 });
  assert.equal(w.ziel, null);
  assert.equal(s.m.size, 0);
});

test('?vergessen löscht und leitet nicht weiter', async () => {
  const s = map(); s.setItem('ofen-login', JSON.stringify({ name: 'ofen', pw: 'alt' }));
  const w = await seite({ speicher: s, suche: '?vergessen' });
  assert.equal(w.ziel, null);
  assert.equal(s.m.size, 0);
});

// --- Gutachten Astra 09.12. ---
test('Befund A2: alte Auto-Prüfung (401) kommt NACH erfolgreicher Handanmeldung → neues Passwort bleibt gemerkt', async () => {
  const s = map(); s.setItem('ofen-login', JSON.stringify({ name: 'ofen', pw: 'alt' }));
  const offen = [];   // Antworten von Hand freigeben, um die Reihenfolge zu steuern
  const fetch = () => new Promise(r => offen.push(r));
  const w = await seite({ speicher: s, fetch });
  assert.equal(offen.length, 1);                       // Auto-Prüfung (altes Passwort) hängt noch
  const absenden_ = absenden(w);                        // Nutzer tippt neues Passwort ('richtig')
  await new Promise(r => setTimeout(r, 0));
  offen[1]({ status: 200 }); await absenden_;           // neue Anmeldung gelingt zuerst
  offen[0]({ status: 401 }); await new Promise(r => setTimeout(r, 0));   // alte Absage kommt danach
  assert.deepEqual(JSON.parse(s.getItem('ofen-login')), { name: 'ofen', pw: 'richtig' });
  assert.equal(w.ziel, 'http://ofen:richtig@ofen.local/');
});

test('Befund A3: ?vergessen bei gesperrtem Speicher meldet NICHT „gelöscht“', async () => {
  const w = await seite({ speicher: kaputt, suche: '?vergessen' });
  assert.doesNotMatch(w.E['#msg'].textContent, /gelöscht\./);
  assert.match(w.E['#msg'].textContent, /nicht/);
});

test('Befund A3: ?vergessen ohne Speicherzugriff meldet NICHT „gelöscht“', async () => {
  const w = await seite({ speicher: 'wirft', suche: '?vergessen' });
  assert.doesNotMatch(w.E['#msg'].textContent, /gelöscht\./);
});

// --- Gutachten Mistral 09.12. ---
test('Befund M3: Vergessen-Link zeigt auf die Adresse OHNE Zugangsdaten', async () => {
  const w = await seite({ speicher: map() });
  assert.equal(w.E['#v'].href, 'http://ofen.local/login?vergessen');
});

test('Befund M4: ESP antwortet mit 403 → Meldung sagt NICHT „nicht erreichbar“', async () => {
  const w = await seite({ speicher: map(), status: 403 });
  await absenden(w);
  assert.equal(w.ziel, null);
  assert.doesNotMatch(w.E['#msg'].textContent, /nicht erreichbar/);
  assert.match(w.E['#msg'].textContent, /403/);
});

test('Netz weg (fetch wirft) → „nicht erreichbar“', async () => {
  const w = await seite({ speicher: map(), fetch: async () => { throw new TypeError('Failed to fetch'); } });
  await absenden(w);
  assert.match(w.E['#msg'].textContent, /nicht erreichbar/);
});
