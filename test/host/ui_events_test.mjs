// test/host/ui_events_test.mjs – connect() aus web/ofen-ui.js: wann geht es zur Login-Seite?
// Gutachten 09.12.: Kimi Befund 1 (Abweisung ≠ 401 → Endlosschleife /login ↔ Ofen-Seite),
// Astra Befund 1 (Nachfrage per fetch öffnet Chromes Login-Fenster – im Wegwerf-Browser gemessen).
// Lösung: keine Nachfrage, sondern Schleifenbremse im sessionStorage (höchstens 1 Sprung je 60 s).
// Lauf: node --test test/host/ui_events_test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

const SRC = fs.readFileSync(new URL('../../web/ofen-ui.js', import.meta.url), 'utf8');
const CONNECT = SRC.match(/\nfunction connect\(\) \{[\s\S]*?\n\}\n/)[0];

const tabSpeicher = (m = new Map()) => ({ m, getItem: k => m.get(k) ?? null, setItem: (k, v) => m.set(k, String(v)) });
const tabKaputt = { getItem() { throw new Error('SecurityError'); }, setItem() { throw new Error('SecurityError'); } };

function lauf({ zustand, speicher }) {
  const w = { href: null, neu: 0, fetches: 0, quellen: [] };
  class ES {
    static CONNECTING = 0; static OPEN = 1; static CLOSED = 2;
    constructor() { this.readyState = ES.CONNECTING; w.quellen.push(this); }
    addEventListener() {}
  }
  const fetch = async () => { w.fetches++; return { status: 401 }; };
  const setTimeout = () => { w.neu++; };
  const location = { set href(u) { w.href = u; } };
  const connect = new Function('EventSource', 'fetch', 'setTimeout', 'location', 'sessionStorage', 'API', 'lastEvent', 'S', 'update',
    CONNECT + '\nreturn connect;')(ES, fetch, setTimeout, location, speicher, 'http://ofen.local', 0, {}, () => {});
  connect();
  const es = w.quellen[0];
  es.readyState = zustand;
  es.onerror?.();
  return w;
}

test('abgewiesen, kein Sprung in letzter Zeit → zur Login-Seite, Zeitpunkt vermerkt', () => {
  const s = tabSpeicher();
  const w = lauf({ zustand: 2, speicher: s });
  assert.equal(w.href, 'http://ofen.local/login');
  assert.ok(Math.abs(Number(s.m.get('ofen-sprung')) - Date.now()) < 1000);
});

test('Kimi 1: abgewiesen, Sprung vor 10 s → KEIN neuer Sprung (Schleifenbremse), später neu verbinden', () => {
  const s = tabSpeicher(new Map([['ofen-sprung', String(Date.now() - 10000)]]));
  const w = lauf({ zustand: 2, speicher: s });
  assert.equal(w.href, null);
  assert.equal(w.neu, 1);
});

test('abgewiesen, letzter Sprung vor 2 min → wieder springen erlaubt', () => {
  const s = tabSpeicher(new Map([['ofen-sprung', String(Date.now() - 120000)]]));
  assert.equal(lauf({ zustand: 2, speicher: s }).href, 'http://ofen.local/login');
});

test('Tab-Speicher gesperrt → sicherheitshalber nicht springen (keine Schleife), später neu verbinden', () => {
  const w = lauf({ zustand: 2, speicher: tabKaputt });
  assert.equal(w.href, null);
  assert.equal(w.neu, 1);
});

test('Astra 1: niemals Nachfrage per fetch (die öffnet Chromes Login-Fenster)', () => {
  for (const speicher of [tabSpeicher(), tabSpeicher(new Map([['ofen-sprung', String(Date.now())]])), tabKaputt]) {
    assert.equal(lauf({ zustand: 2, speicher }).fetches, 0);
  }
});

test('Netzfehler (CONNECTING) → nichts tun, Browser verbindet selbst', () => {
  const w = lauf({ zustand: 0, speicher: tabSpeicher() });
  assert.equal(w.href, null);
  assert.equal(w.neu, 0);
});
