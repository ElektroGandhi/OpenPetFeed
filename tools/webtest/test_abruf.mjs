// Web-App-Test für 3.12: Last am Board. Der volle Verlauf (bis 3000 Einträge, ~0,5 MB) nur beim Start, nach einer
// Änderung (state.v) und alle 10 min, sonst nur die neuesten 48; Chips nur nach einer Änderung, Einstellungen höchstens
// einmal pro Minute; kein Abruf im Hintergrund-Tab; Foto-Anfragen mit Zugangsschutz; „Zielgewicht ändern“ mit
// Füllziel; der Mock liefert keine Dateien außerhalb von web/. Läuft gegen den Board-Mock (Uhr der Seite gesteuert).
import { createRequire } from 'module';
import http from 'http';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const post = (path, body, h = {}) => fetch(base + path, { method: 'POST', headers: h, body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// the mock serves web/ only: "/../" must not reach the rest of the repository
const raw = path => new Promise(res => http.get(base + '/x', { path }, r => { r.resume(); res(r.statusCode); }).on('error', () => res(0)));
const trav = [await raw('/../tools/webtest/README.md'), await raw('/%2e%2e/README.md')];
check(trav.every(s => s === 404), `Mock: kein Pfad aus web/ hinaus (${trav.join('/')})`);

await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat' });
const t1 = Math.floor(Date.now() / 1000) - 30 * 86400;   // 65 entries: the newest 48 are only a part of them
for (let i = 0; i < 60; i++) await post('/__event', { t: t1 + i * 3600, dev: 0, action: 1, secs: 50, l_from: 40, l_to: 30, r_from: 30, r_to: 30 });
const b = await chromium.launch({ executablePath: chrome });
const pg = await (await b.newContext({ viewport: { width: 390, height: 844 } })).newPage();
pg.on('pageerror', e => errors.push(String(e)));
const req = [];
pg.on('request', r => { const u = new URL(r.url()); if (u.pathname.startsWith('/api/')) req.push(u.pathname + u.search); });
const since = n => req.slice(n);
const poll = async () => { await pg.clock.runFor(10000); await pg.waitForTimeout(700); };
await pg.clock.install(); await pg.clock.pauseAt(Date.now() + 1000);   // page timers only run when the test says so
await pg.goto(base + '/'); await pg.waitForTimeout(1500);

let r = since(0);
check(r.filter(u => u.startsWith('/api/state')).length === 1, `Start: ein Ladevorgang, nicht zwei (${r.filter(u => u.startsWith('/api/state')).length}× /api/state)`);
check(r.includes('/api/events'), 'Start: voller Verlauf');
const n0 = await pg.evaluate('allEvents.length');
let mark = req.length;
await poll(); await poll();
r = since(mark);
const evq = r.filter(u => u.startsWith('/api/events'));
check(evq.length === 2 && evq.every(u => u === '/api/events?limit=48'), `2. und 3. Abruf: nur die neuesten 48 (${evq.join(', ')})`);
check(!r.some(u => u.startsWith('/api/chips')), `Chips nur nach einer Änderung (${r.filter(u => u.startsWith('/api/chips')).length}×)`);
check(!r.some(u => u.startsWith('/api/settings')), `Einstellungen höchstens einmal pro Minute (${r.filter(u => u.startsWith('/api/settings')).length}×)`);

// a new event arrives; one already loaded changes (other grams after taring): both show, nothing twice
const now = Math.floor(Date.now() / 1000);
await post('/__event', { t: now - 60, dev: 0, action: 5, secs: 33, l_from: 1, l_to: 77, r_from: 2, r_to: 2 });
await post('/__event', { at: 1, l_to: 12.5 });
await poll();
const evs = await pg.evaluate('allEvents.map(e => [e.t, e.dev, e.action, e.secs, e.l_to])');
const keys = new Set(evs.map(e => e.slice(0, 4).join()));
check(evs.length === n0 + 1 && keys.size === evs.length, `neuer Eintrag dazu, keiner doppelt (${n0} → ${evs.length}, ${keys.size} verschieden)`);
check(evs.some(e => e[3] === 33 && e[4] === 77) && evs.filter(e => e[4] === 12.5).length === 1, 'neuer Eintrag da, geänderter Eintrag ersetzt');

// a change on the board (state.v): the full history and the chips again
mark = req.length;
await post('/api/settings', { med_on: true });
await poll();
r = since(mark);
check(r.includes('/api/events') && r.includes('/api/chips'), `Änderung am Board: voller Verlauf und Chips (${r.filter(u => /events|chips/.test(u)).join(', ')})`);
// every 10 minutes the full history anyway
mark = req.length;
await pg.clock.fastForward(610000); await pg.waitForTimeout(700);
check(since(mark).includes('/api/events'), 'nach 10 min wieder der volle Verlauf');

// background tab: no polling; back in front: load at once
const vis = h => pg.evaluate(h => { Object.defineProperty(document, 'hidden', { configurable: true, get: () => h });
  document.dispatchEvent(new Event('visibilitychange')); }, h);
await vis(true); await pg.waitForTimeout(300);
mark = req.length;
await poll(); await poll(); await poll();
check(since(mark).length === 0, `Hintergrund: keine Abrufe (${since(mark).join(', ') || 'keine'})`);
mark = req.length;
await vis(false); await pg.waitForTimeout(700);
check(since(mark).some(u => u.startsWith('/api/state')), 'wieder sichtbar: sofort geladen');

// "Zielgewicht ändern" while the fill target is on (no stepper on the page)
await post('/api/settings', { kcal_on: true });
await post('/api/fill', { dev: 0, on: true });
await pg.clock.fastForward(61000); await pg.waitForTimeout(900);
await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(500);
await pg.click('[data-act="quick"]'); await pg.waitForTimeout(300);
await pg.click('[data-act="quick-target"]'); await pg.waitForTimeout(900);
check(await pg.evaluate('tab') === 'feeder' && await pg.evaluate('store.get("tab")') === 'feeder', 'Zielgewicht ändern mit Füllziel: Napf-Seite, gemerkt');

check(await pg.evaluate(`esc("'<a>")`) === '&#39;&lt;a&gt;', "esc(): auch ' maskiert");

// photo requests go through the access token like every other change: 401 asks for the key
const on = await (await post('/api/token', { on: true })).json();
await pg.evaluate(() => removePhoto(0).catch(() => 0)); await pg.waitForTimeout(500);
check(await pg.isVisible('#tokin'), 'Foto löschen ohne Schlüssel: Fenster „Zugangsschlüssel“');
await post('/api/token', { on: false }, { Authorization: 'Bearer ' + on.token });

check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
