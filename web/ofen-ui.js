// Eigene Oberfläche für die Ofensteuerung (wird per web_server.js_include in die Firmware eingebettet).
// Spricht nur die normale ESPHome-REST-API (/events + POST /<domain>/<name>/<aktion>).
// Die Leitplanken sitzen in der Firmware (mcz_ofen); hier wird nur zusätzlich vorher gewarnt.
// Ehrlichkeit: Der Funk hat keinen Rückkanal -> angezeigt wird, was GESENDET wurde, nie "Ofen ist an".

const E = {
  mode: 'select/Betriebsart', l1: 'select/Lüfter 1', l2: 'select/Lüfter 2',
  stufe: 'number/Brennstufe (Manuell, Timer)', soll: 'number/Solltemperatur (Auto)',
  tEin: 'time/Timer ein', tAus: 'time/Timer aus', resend: 'button/Erneut senden',
  temp: 'sensor/Raumtemperatur', hum: 'sensor/Luftfeuchte', rssi: 'sensor/WLAN-Signal',
  sent: 'text_sensor/Zuletzt gesendet', reg: 'text_sensor/Regelung', verlauf: 'text_sensor/Verlauf',
  tAktiv: 'switch/Timer aktiv', tStart: 'select/Timer startet mit',
};
const MODES = ['Aus', 'Manuell', 'Auto'];
const FANS = ['aus', '1', '2', '3', '4', '5', 'auto'];
const S = {};            // letzter Zustand je Entität
let lastEvent = 0;

const CSS = `
:root{--bg:#120e0b;--iron:#1d1713;--iron2:#262019;--line:#3a3028;--ash:#8a7d72;--txt:#f3e9df;--dim:#b3a495;
--ember:#ff6b1a;--ember2:#ffb347;--glow:rgba(255,107,26,.35);--ok:#7bd88f;--bad:#ff5a4f;
--serif:"Iowan Old Style","Palatino Linotype",Palatino,"Book Antiqua",Georgia,serif;
--sans:-apple-system,"Segoe UI",system-ui,"Noto Sans",sans-serif;}
*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}
html{background:var(--bg)}
body{font-family:var(--sans);color:var(--txt);min-height:100vh;
background:radial-gradient(120% 60% at 50% -10%,#3a1d0c 0%,transparent 60%),
radial-gradient(80% 40% at 100% 100%,#1f130b 0%,transparent 70%),var(--bg);}
body:before{content:"";position:fixed;inset:0;pointer-events:none;opacity:.07;mix-blend-mode:overlay;
background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='160' height='160'%3E%3Cfilter id='n'%3E%3CfeTurbulence baseFrequency='.85' numOctaves='3'/%3E%3C/filter%3E%3Crect width='100%25' height='100%25' filter='url(%23n)'/%3E%3C/svg%3E")}
esp-app{display:none}
main{max-width:520px;margin:0 auto;padding:18px 16px 40px;display:flex;flex-direction:column;gap:14px}
.top{display:flex;justify-content:space-between;align-items:center;font-size:12px;letter-spacing:.18em;text-transform:uppercase;color:var(--dim)}
.brand b{color:var(--txt);font-family:var(--serif);font-size:17px;letter-spacing:.06em;text-transform:none;font-weight:600;margin-right:8px}
.live{display:flex;gap:7px;align-items:center}
.dot{width:8px;height:8px;border-radius:50%;background:var(--bad);box-shadow:0 0 0 0 var(--bad)}
.live.on .dot{background:var(--ok);animation:ping 2.4s infinite}
@keyframes ping{0%{box-shadow:0 0 0 0 rgba(123,216,143,.6)}80%,100%{box-shadow:0 0 0 7px rgba(123,216,143,0)}}
.card{background:linear-gradient(180deg,var(--iron2),var(--iron));border:1px solid var(--line);border-radius:18px;padding:16px;
box-shadow:inset 0 1px 0 rgba(255,255,255,.04),0 10px 30px rgba(0,0,0,.35);animation:rise .5s both}
.card:nth-of-type(2){animation-delay:.05s}.card:nth-of-type(3){animation-delay:.1s}.card:nth-of-type(4){animation-delay:.15s}.card:nth-of-type(5){animation-delay:.2s}
@keyframes rise{from{opacity:0;transform:translateY(10px)}}
.lbl{font-size:11px;letter-spacing:.2em;text-transform:uppercase;color:var(--ash);margin-bottom:10px;display:flex;justify-content:space-between;gap:8px}
.lbl i{font-style:normal;letter-spacing:.05em;text-transform:none;color:var(--ash)}
.hero{display:grid;grid-template-columns:118px 1fr;gap:14px;align-items:center;position:relative;overflow:hidden}
.hero:after{content:"";position:absolute;left:-40px;bottom:-60px;width:220px;height:220px;border-radius:50%;
background:radial-gradient(circle,var(--glow),transparent 65%);opacity:var(--heat,0);transition:opacity 1.2s;pointer-events:none}
.fire{height:150px;position:relative;z-index:1}
.fire svg{width:100%;height:100%;overflow:visible}
.fl{transform-origin:60px 140px;transform:scaleY(var(--h,0)) scaleX(calc(.6 + var(--h,0)*.4));transition:transform 1.4s cubic-bezier(.3,1.4,.5,1)}
.fl path{transform-origin:60px 140px}
.f1{animation:flick 1.7s ease-in-out infinite}.f2{animation:flick 1.3s ease-in-out infinite reverse}.f3{animation:flick 1.05s ease-in-out infinite}
@keyframes flick{0%,100%{transform:scale(1,1) skewX(0)}30%{transform:scale(.96,1.05) skewX(-3deg)}65%{transform:scale(1.03,.96) skewX(2deg)}}
.coal{transition:fill 1.2s}
.temp{font-family:var(--serif);font-size:68px;line-height:.9;font-weight:500;letter-spacing:-.02em;z-index:1}
.temp sup{font-size:26px;vertical-align:top;margin-left:2px;color:var(--ember2)}
.sub{color:var(--dim);font-size:13px;margin-top:6px}
.state{grid-column:1/-1;z-index:1;border-top:1px dashed var(--line);padding-top:12px;display:flex;flex-direction:column;gap:6px}
.reg{font-family:var(--serif);font-style:italic;font-size:16px;color:var(--txt)}
.reg.warn{color:var(--bad);font-style:normal;font-family:var(--sans);font-weight:600;font-size:14px}
.sent{font-size:12px;color:var(--ash);line-height:1.4}
.sent b{color:var(--ember2);font-weight:600}
.seg{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;background:#0f0c0a;border:1px solid var(--line);border-radius:14px;padding:5px}
.seg button,.chips button,.pips button,.step button,.btn{font:inherit;color:var(--dim);background:transparent;border:0;cursor:pointer}
.seg button{padding:13px 4px;border-radius:10px;font-weight:600;font-size:14px;transition:all .25s;position:relative}
.seg button.act{color:#1a0d04;background:linear-gradient(180deg,var(--ember2),var(--ember));box-shadow:0 4px 18px var(--glow)}
.seg button.act.off{background:linear-gradient(180deg,#5a4e45,#3f3630);color:var(--txt);box-shadow:none}
.seg button.arm{color:var(--txt);outline:2px solid var(--ember);animation:pulse .8s infinite alternate}
@keyframes pulse{to{outline-color:transparent}}
.hint{font-size:12px;color:var(--ember2);min-height:16px;margin-top:8px;text-align:center}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:14px}
.dimmed{opacity:.42;filter:saturate(.4);transition:opacity .3s}
.dimmed:hover,.dimmed:focus-within{opacity:.8}
.pips{display:flex;gap:7px;align-items:flex-end;height:64px}
.pips button{flex:1;border-radius:9px;background:#110d0a;border:1px solid var(--line);display:flex;align-items:flex-end;justify-content:center;
padding-bottom:6px;font-weight:700;font-size:14px;transition:all .3s}
.pips button.on{color:#1a0d04;border-color:transparent;background:linear-gradient(0deg,var(--ember),var(--ember2));box-shadow:0 0 16px var(--glow)}
.pips button:disabled{cursor:not-allowed;color:#4d423a;background:repeating-linear-gradient(135deg,#110d0a 0 5px,#1a1410 5px 10px)}
.step{display:flex;align-items:center;justify-content:space-between;gap:8px}
.step button{width:46px;height:46px;border-radius:12px;border:1px solid var(--line);background:#110d0a;font-size:24px;color:var(--txt)}
.step .v{font-family:var(--serif);font-size:34px}
.times{display:flex;gap:10px}
.times label{flex:1;font-size:11px;color:var(--ash);letter-spacing:.12em;text-transform:uppercase;display:flex;flex-direction:column;gap:5px}
input[type=time]{font:inherit;font-family:var(--serif);font-size:24px;color:var(--txt);background:#110d0a;border:1px solid var(--line);border-radius:10px;padding:6px 8px;width:100%;color-scheme:dark}
.fan{display:grid;grid-template-columns:44px 1fr;gap:12px;align-items:center}
.fan+.fan{margin-top:14px}
.fan svg{width:44px;height:44px}
.rot{transform-origin:22px 22px;animation:spin var(--spd,0s) linear infinite}
@keyframes spin{to{transform:rotate(360deg)}}
.fan .n{font-size:12px;color:var(--dim);margin-bottom:6px}
.chips{display:grid;grid-template-columns:repeat(7,1fr);gap:4px}
.chips button{padding:9px 0;border-radius:8px;background:#110d0a;border:1px solid var(--line);font-size:13px;font-weight:600}
.chips button.on{background:var(--txt);color:#1a0d04;border-color:transparent}
.chips button:disabled{opacity:.25;cursor:not-allowed}
.busy{animation:busy .7s infinite alternate}
@keyframes busy{to{opacity:.45}}
.tog{width:52px;height:30px;border-radius:15px;border:1px solid var(--line);background:#110d0a;position:relative;cursor:pointer;transition:background .3s}
.tog:after{content:"";position:absolute;top:3px;left:3px;width:22px;height:22px;border-radius:50%;background:var(--ash);transition:all .3s}
.tog.on{background:linear-gradient(90deg,var(--ember),var(--ember2));border-color:transparent}
.tog.on:after{left:25px;background:#fff}
.thead{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px}
.thead .lbl{margin:0}
.start{display:grid;grid-template-columns:1fr 1fr;gap:6px;margin-bottom:12px}
.start button{font:inherit;padding:9px;border-radius:9px;border:1px solid var(--line);background:#110d0a;color:var(--dim);font-weight:600;font-size:13px;cursor:pointer}
.start button.on{background:var(--txt);color:#1a0d04;border-color:transparent}
.next{margin-top:12px;font-size:13px;color:var(--dim)}
.next b{color:var(--ember2)}
.tbody{transition:opacity .3s}
.toff .tbody{opacity:.45}
.verlauf{list-style:none;font-size:13px;line-height:1.5;color:var(--dim);font-variant-numeric:tabular-nums}
.verlauf li{padding:5px 0;border-bottom:1px dashed var(--line)}
.verlauf li:last-child{border:0}
.verlauf li:first-child{color:var(--txt)}
.verlauf b{color:var(--ash);font-weight:500;margin-right:8px}
.foot{display:flex;gap:10px;align-items:center;justify-content:space-between;flex-wrap:wrap}
.btn{padding:12px 16px;border-radius:12px;border:1px solid var(--line);background:#110d0a;color:var(--txt);font-weight:600}
.meta{font-size:11px;color:var(--ash);line-height:1.6;text-align:right}
.meta a{color:var(--dim)}
.note{font-size:11px;color:var(--ash);text-align:center;line-height:1.5;padding:0 10px}
@media (max-width:380px){.grid2{grid-template-columns:1fr}.temp{font-size:56px}}
@media (prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}
`;

const FLAME = `<svg viewBox="0 0 120 150" aria-hidden="true">
<defs>
<linearGradient id="g1" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#ff4d00"/><stop offset=".7" stop-color="#ff8a1a"/><stop offset="1" stop-color="#ffcf5a" stop-opacity=".0"/></linearGradient>
<linearGradient id="g2" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#ff9a1a"/><stop offset="1" stop-color="#ffe08a"/></linearGradient>
<linearGradient id="g3" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fff3c4"/><stop offset="1" stop-color="#fff"/></linearGradient>
</defs>
<g class="fl" id="fl">
<path class="f1" fill="url(#g1)" d="M60 4C70 34 98 52 98 92c0 26-17 46-38 46S22 118 22 92c0-22 12-30 16-48 8 12 6 24 14 26C50 46 54 24 60 4z"/>
<path class="f2" fill="url(#g2)" d="M60 46c6 18 24 30 24 54 0 18-11 32-24 32s-24-14-24-32c0-14 8-20 11-31 5 8 4 15 9 17-1-16 1-28 4-40z"/>
<path class="f3" fill="url(#g3)" d="M60 84c4 10 12 18 12 30 0 9-5 16-12 16s-12-7-12-16c0-11 8-17 12-30z"/>
</g>
<g id="coal"><ellipse class="coal" cx="38" cy="142" rx="16" ry="6"/><ellipse class="coal" cx="62" cy="144" rx="18" ry="6"/><ellipse class="coal" cx="84" cy="142" rx="14" ry="5"/></g>
</svg>`;

const fanSvg = id => `<svg viewBox="0 0 44 44" aria-hidden="true"><circle cx="22" cy="22" r="20" fill="none" stroke="#3a3028"/>
<g class="rot" id="${id}" fill="#b3a495">${[0, 120, 240].map(a =>
  `<path transform="rotate(${a} 22 22)" d="M22 22c-1-7 1-14 7-15 4 0 5 4 3 7-2 4-6 6-10 8z"/>`).join('')}
<circle cx="22" cy="22" r="3.2" fill="#f3e9df"/></g></svg>`;

const $ = s => document.querySelector(s);
const esc = t => String(t).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const de = (n, d = 1) => Number(n).toLocaleString('de-DE', { minimumFractionDigits: d, maximumFractionDigits: d });

function render() {
  document.title = 'Ofen';
  const m = document.createElement('meta'); m.name = 'viewport'; m.content = 'width=device-width,initial-scale=1';
  document.head.append(m);
  const st = document.createElement('style'); st.textContent = CSS; document.head.append(st);
  const main = document.createElement('main');
  main.innerHTML = `
<div class="top"><div class="brand"><b>MCZ Nima</b>Air</div><div class="live" id="live"><span class="dot"></span><span id="clock">offline</span></div></div>
<section class="card hero"><div class="fire">${FLAME}</div>
<div><div class="temp" id="temp">–<sup>°</sup></div><div class="sub" id="hum">Raum · Luftfeuchte –</div></div>
<div class="state"><div class="reg" id="reg">verbinde …</div><div class="sent" id="sent"></div></div></section>
<section class="card"><div class="lbl">Betriebsart <i id="modeInfo"></i></div>
<div class="seg" id="seg">${MODES.map(x => `<button data-m="${x}">${x}</button>`).join('')}</div><div class="hint" id="hint"></div></section>
<div class="grid2">
<section class="card" id="cStufe"><div class="lbl">Brennstufe <i>Manuell</i></div>
<div class="pips" id="pips">${[1, 2, 3, 4].map(n => `<button data-s="${n}" style="height:${34 + n * 7}px">${n}</button>`).join('')}
<button disabled style="height:68px" title="Stufe 5 ist in der Firmware gesperrt">5</button></div></section>
<section class="card" id="cSoll"><div class="lbl">Soll <i>Auto</i></div>
<div class="step"><button data-d="-0.5" aria-label="kälter">−</button><span class="v" id="soll">–</span><button data-d="0.5" aria-label="wärmer">+</button></div></section>
</div>
<section class="card" id="cTimer"><div class="thead"><div class="lbl">Timer <i>täglich</i></div>
<button class="tog" id="tog" role="switch" aria-label="Timer an/aus"></button></div>
<div class="tbody"><div class="start" id="start"><button data-t="Manuell">Start mit Manuell</button><button data-t="Auto">Start mit Auto</button></div>
<div class="times"><label>ein<input type="time" id="tEin"></label><label>aus<input type="time" id="tAus"></label></div></div>
<div class="next" id="next"></div></section>
<section class="card"><div class="lbl">Lüfter <i>einer bleibt immer auf auto</i></div>
${[1, 2].map(n => `<div class="fan">${fanSvg('rot' + n)}<div><div class="n">Lüfter ${n}${n === 1 ? ' · Raum' : ' · Kanal'}</div>
<div class="chips" id="chips${n}">${FANS.map(f => `<button data-f="${f}">${f === 'auto' ? 'A' : f === 'aus' ? '0' : f}</button>`).join('')}</div></div></div>`).join('')}
</section>
<section class="card"><div class="lbl">Verlauf <i>seit dem letzten Neustart</i></div><ul class="verlauf" id="verlauf"><li>–</li></ul></section>
<div class="foot"><button class="btn" id="resend">↻ Erneut senden</button>
<div class="meta"><span id="rssi">WLAN –</span></div></div>
<p class="note">Funk ohne Rückmeldung: Die Seite zeigt, was gesendet wurde – nicht, was der Ofen gerade tut.</p>`;
  document.body.prepend(main);
  wire();
}

// Wird die Seite als http://name:pass@ofen.local geöffnet, erben relative Adressen die
// Zugangsdaten – fetch() verweigert das, EventSource auch. location.origin hat sie nicht;
// die Anmeldung schickt der Browser trotzdem mit (er hat sie für diese Adresse gemerkt).
const API = location.origin;

// Werte sind absolute Zustände → ein zweiter Versuch ist meist harmlos. Ausnahme Betriebsart: Kam der
// erste Versuch doch an und hat inzwischen jemand anderes umgeschaltet (z. B. Aus vom zweiten Handy),
// würde die Wiederholung das überschreiben. Deshalb dort kein automatischer zweiter Versuch.
// Klappt es nicht, bleibt die Meldung 20 s stehen (mit Uhrzeit), damit man sie ablesen kann.
async function post(key, action, param, value) {
  const [domain, name] = key.split('/');
  const q = param ? `?${param}=${encodeURIComponent(value)}` : '';
  const url = `${API}/${domain}/${encodeURIComponent(name)}/${action}${q}`;
  let err;
  const betriebsart = key === E.mode;
  const versuche = betriebsart ? 1 : 2;
  for (let versuch = 1; versuch <= versuche; versuch++) {
    try {
      // Betriebsart mit Zeitlimit: Ein hängender Auftrag darf ein späteres „Aus“ nicht aufhalten.
      const r = await fetch(url, betriebsart ? { method: 'POST', signal: AbortSignal.timeout(5000) } : { method: 'POST' });
      if (r.ok) return;
      if (r.status === 401) { location.href = API + '/login'; return; }   // Anmeldung weg → neu anmelden
      err = new Error('ESP antwortet ' + r.status);
    } catch (e) { err = e; }
    console.warn('POST', versuch, url, err.message);
    if (versuch < versuche) await new Promise(res => setTimeout(res, 1500));
  }
  const zeit = new Date().toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' });
  hint(`${zeit} Nicht angekommen: ${name}${value != null ? ' → ' + value : ''}. Bitte nochmal tippen. (${err.message})`, 20000);
}

let hintT;
function hint(t, ms = 4000) { const h = $('#hint'); h.textContent = t; clearTimeout(hintT); hintT = setTimeout(() => h.textContent = '', ms); }

let armed = null, armT, sollT, sollV;
let modusKette = Promise.resolve();
function wire() {
  $('#seg').onclick = e => {
    const b = e.target.closest('button'); if (!b) return;
    const m = b.dataset.m;
    if (S[E.mode]?.value === m) return;
    // Zweimal tippen: An/Aus kostet Zündung + Asche im Brennkorb, also nichts aus Versehen.
    if (armed !== m) {
      armed = m; clearTimeout(armT);
      document.querySelectorAll('.seg button').forEach(x => x.classList.toggle('arm', x === b));
      hint(`Nochmal auf „${m}“ tippen zum Bestätigen`);
      armT = setTimeout(() => { armed = null; b.classList.remove('arm'); }, 3500);
      return;
    }
    armed = null; b.classList.remove('arm'); b.classList.add('busy'); hint('');
    // Strikt nacheinander: Der nächste Wechsel startet erst, wenn der vorige angekommen oder gescheitert ist.
    // So kann ein verzögertes älteres „Manuell“ kein späteres „Aus“ überholen.
    modusKette = modusKette.then(() => post(E.mode, 'set', 'option', m));
  };
  $('#pips').onclick = e => {
    const b = e.target.closest('button[data-s]'); if (!b) return;
    b.classList.add('busy'); post(E.stufe, 'set', 'value', b.dataset.s);
  };
  $('#cSoll').onclick = e => {
    const b = e.target.closest('button[data-d]'); if (!b) return;
    const cur = sollV ?? Number(S[E.soll]?.value ?? 21);
    sollV = Math.min(26, Math.max(15, cur + Number(b.dataset.d)));
    $('#soll').textContent = de(sollV) + '°'; $('#soll').classList.add('busy');
    clearTimeout(sollT);
    sollT = setTimeout(() => { post(E.soll, 'set', 'value', sollV); sollV = undefined; }, 900);
  };
  for (const [id, key] of [['#tEin', E.tEin], ['#tAus', E.tAus]])
    $(id).onchange = e => e.target.value && post(key, 'set', 'value', e.target.value + ':00');
  for (const n of [1, 2]) $('#chips' + n).onclick = e => {
    const b = e.target.closest('button'); if (!b || b.disabled) return;
    b.classList.add('busy'); post(n === 1 ? E.l1 : E.l2, 'set', 'option', b.dataset.f);
  };
  $('#tog').onclick = e => {
    const on = S[E.tAktiv]?.on; e.currentTarget.classList.add('busy');
    post(E.tAktiv, on ? 'turn_off' : 'turn_on');
  };
  $('#start').onclick = e => {
    const b = e.target.closest('button'); if (!b) return;
    b.classList.add('busy'); post(E.tStart, 'set', 'option', b.dataset.t);
  };
  $('#resend').onclick = e => { e.target.classList.add('busy'); post(E.resend, 'press');
    setTimeout(() => e.target.classList.remove('busy'), 1500); };
}

function update() {
  const v = k => S[k]?.value;
  const mode = v(E.mode), l1 = v(E.l1), l2 = v(E.l2);
  const t = v(E.temp);
  $('#temp').innerHTML = (t == null || Number.isNaN(Number(t)) ? '–' : de(t)) + '<sup>°</sup>';
  $('#hum').textContent = `Raum · Luftfeuchte ${v(E.hum) == null ? '–' : Math.round(v(E.hum)) + ' %'}`;

  document.querySelectorAll('.seg button').forEach(b => {
    const on = b.dataset.m === mode;
    b.classList.toggle('act', on); b.classList.toggle('off', on && mode === 'Aus');
    if (on) b.classList.remove('busy');
  });
  const info = { Aus: 'Aus gesendet (ohne Rückmeldung)', Manuell: 'feste Stufe', Auto: 'regelt nach Raumtemperatur' };
  $('#modeInfo').textContent = info[mode] || '';
  $('#cStufe').classList.toggle('dimmed', mode !== 'Manuell');
  $('#cSoll').classList.toggle('dimmed', mode !== 'Auto');

  // Timer: Schalter, „Start mit“, nächster Schaltpunkt (nach der Uhr des Handys)
  const tOn = !!S[E.tAktiv]?.on, tStart = v(E.tStart) || 'Manuell';
  $('#tog').classList.toggle('on', tOn); $('#tog').classList.remove('busy');
  $('#tog').setAttribute('aria-checked', tOn);
  $('#cTimer').classList.toggle('toff', !tOn);
  document.querySelectorAll('#start button').forEach(b => {
    const on = b.dataset.t === tStart; b.classList.toggle('on', on); if (on) b.classList.remove('busy');
  });
  const mins = x => { const [h, m] = String(x || '').split(':').map(Number); return h * 60 + m; };
  const an = mins(v(E.tEin)), aus = mins(v(E.tAus));
  let nx = '';
  if (!tOn) nx = 'Timer ist aus – schaltet nichts.';
  else if (Number.isNaN(an) || Number.isNaN(aus)) nx = '';
  else if (an === aus) nx = 'Ein = Aus – Timer schaltet nie.';
  else {
    const d = new Date(), now = d.getHours() * 60 + d.getMinutes();
    const fwd = t => ((t - now) % 1440 + 1440) % 1440 || 1440;
    const isAn = fwd(an) < fwd(aus), t = isAn ? an : aus;
    const hhmm = String(Math.floor(t / 60)).padStart(2, '0') + ':' + String(t % 60).padStart(2, '0');
    const tag = now + fwd(t) >= 1440 ? 'morgen ' : '';
    nx = `Nächster Schaltpunkt: <b>${tag}${hhmm}</b> → ${isAn ? 'an (' + tStart + ')' : 'aus'}`;
  }
  $('#next').innerHTML = nx;
  const vl = (v(E.verlauf) || '').split('\n').filter(Boolean);
  $('#verlauf').innerHTML = vl.length ? vl.map(z => `<li><b>${esc(z.slice(0, 5))}</b>${esc(z.slice(6))}</li>`).join('') : '<li>–</li>';

  const stufe = Number(v(E.stufe));
  document.querySelectorAll('#pips button[data-s]').forEach(b => {
    const n = Number(b.dataset.s); b.classList.toggle('on', n <= stufe); if (n === stufe) b.classList.remove('busy');
  });
  if (sollV === undefined && v(E.soll) != null) { $('#soll').textContent = de(v(E.soll)) + '°'; $('#soll').classList.remove('busy'); }
  for (const [id, key] of [['#tEin', E.tEin], ['#tAus', E.tAus]]) {
    const el = $(id); if (document.activeElement !== el && v(key)) el.value = String(v(key)).slice(0, 5);
  }
  for (const [n, me, other] of [[1, l1, l2], [2, l2, l1]]) {
    document.querySelectorAll(`#chips${n} button`).forEach(b => {
      const f = b.dataset.f; b.classList.toggle('on', f === me); if (f === me) b.classList.remove('busy');
      b.disabled = f !== 'auto' && other !== undefined && other !== 'auto';
      b.title = b.disabled ? 'Gesperrt: der andere Lüfter steht nicht auf auto' : '';
    });
  }

  // Flamme = zuletzt GESENDETER Zustand (aus "HH:MM an, Stufe X, Lüfter a/b ...")
  const sent = v(E.sent) || '';
  const mm = sent.match(/^(\S+) (an|aus)(?:, Stufe (\d), Lüfter (\S+)\/(\S+))?/);
  const lit = mm && mm[2] === 'an', sStufe = lit ? Number(mm[3]) : 0;
  $('#fl').style.setProperty('--h', lit ? (0.35 + sStufe * 0.16).toFixed(2) : 0);
  document.querySelector('.hero').style.setProperty('--heat', lit ? 0.4 + sStufe * 0.15 : 0);
  document.querySelectorAll('.coal').forEach(c => c.setAttribute('fill', lit ? '#ff6b1a' : '#4a3f38'));
  $('#sent').innerHTML = mm ? `Zuletzt gesendet <b>${mm[1]}</b> · ${lit ? `an, Stufe ${mm[3]}, Lüfter ${mm[4]} / ${mm[5]}` : 'aus'}`
    : (sent ? 'Zuletzt gesendet: ' + sent : 'Noch nichts gesendet');
  const speed = f => f === 'aus' || f == null ? '0s' : f === 'auto' ? '2.6s' : (2.2 - Number(f) * 0.36).toFixed(2) + 's';
  $('#rot1').style.setProperty('--spd', lit ? speed(mm[4]) : '0s');
  $('#rot2').style.setProperty('--spd', lit ? speed(mm[5]) : '0s');

  const reg = v(E.reg) || '';
  const r = $('#reg'); r.textContent = reg || '–';
  r.classList.toggle('warn', /GESPERRT|FEHLER/.test(reg));
  const rs = v(E.rssi);
  $('#rssi').textContent = rs == null ? 'WLAN –' : `WLAN ${Math.round(rs)} dBm${rs < -80 ? ' · schwach' : ''}`;
}

function connect() {
  const es = new EventSource(`${API}/events`);
  const seen = () => { lastEvent = Date.now(); };
  es.addEventListener('ping', seen);
  es.addEventListener('state', e => {
    seen();
    try {
      const d = JSON.parse(e.data);
      if (d.id.startsWith('switch/')) d.on = d.value === true || d.state === 'ON';
      S[d.id] = { ...S[d.id], ...d };
    } catch (_) { return; }
    update();
  });
  // EventSource verbindet bei Netzfehlern selbst neu (readyState CONNECTING). CLOSED heißt: der ESP hat
  // abgewiesen – meist 401 (Anmeldung weg) → /login meldet gemerkt neu an und springt zurück.
  // Schleifenbremse: höchstens ein Sprung je 60 s (Tab-Speicher). Weist der ESP aus anderem Grund ab
  // (z. B. 403 Origin-Prüfung), gäbe es sonst eine Endlosschleife /login ↔ Ofen-Seite; dann „offline“
  // lassen und alle 10 s neu versuchen. KEINE Nachfrage per fetch: die öffnet Chromes Login-Fenster
  // (gemessen 09.12. im Wegwerf-Browser).
  es.onerror = () => {
    if (es.readyState !== EventSource.CLOSED) return;
    let seit = 0;   // ms seit dem letzten Sprung; Tab-Speicher gesperrt → 0 = „gerade gesprungen“ (keine Schleife)
    try { seit = Date.now() - Number(sessionStorage.getItem('ofen-sprung') || 0); } catch (_) {}
    if (seit > 60000) {
      try { sessionStorage.setItem('ofen-sprung', String(Date.now())); location.href = API + '/login'; return; } catch (_) {}
    }
    setTimeout(connect, 10000);
  };
}

setInterval(() => {
  const on = Date.now() - lastEvent < 20000;
  $('#live').classList.toggle('on', on);
  $('#clock').textContent = on ? new Date().toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' }) : 'offline';
}, 1000);

render();
connect();
