// Web-App-Test für 3.14: schneller Start. Letzter Stand sofort aus dem Browser-Speicher, frische Werte danach, Ändern erst
// mit frischen Werten; die App-Datei kommt aus dem Browser-Cache und erneuert sich nach einem Firmware-Update selbst.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };
const wait = ms => new Promise(r => setTimeout(r, ms));

await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat' });
const now = Math.floor(Date.now() / 1000), d0 = new Date(); d0.setHours(0, 0, 0, 0);
const T0 = d0.getTime() / 1000, at = f => Math.round(T0 + (now - T0) * f);   // today, between midnight and now
const ev = (t, l) => post('/__event', { t, dev: 0, action: 1, secs: 20, l_from: 30, l_to: 30 - l, r_from: 30, r_to: 30 });
for (let i = 0; i < 55; i++) await ev(now - 30 * 86400 + i * 3600, 5);
await ev(at(.2), 12); for (const f of [.3, .4, .5]) await ev(at(f), 0);

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
let mode = 'slow', open = [], posts = 0, done = [];
await ctx.route('**/api/**', async r => {
  const u = new URL(r.request().url());
  if (r.request().method() === 'POST') posts++;
  if (mode === 'hang') { open.push(r); return; }
  if (mode === 'slow') await wait(u.pathname + u.search === '/api/events' ? 1500 : 150);
  await r.continue().catch(() => 0); done.push(u.pathname + u.search);
});
const page = async () => { const p = await ctx.newPage(); p.on('pageerror', e => errors.push(String(e))); return p; };
let pg = await page();
await pg.goto(base + '/');
check(await pg.isVisible('.skel') && await pg.$$eval('nav button', b => new Set(b.map(x => x.getBoundingClientRect().top)).size) === 1, 'erster Start: Platzhalter, Leiste einzeilig');
await pg.waitForSelector('.stats3');
check(!done.includes('/api/events'), 'erster Start: Inhalt da, bevor der volle Verlauf geladen ist');
await pg.waitForFunction('live && allEvents.length > 50');
check(await pg.isHidden('#stale'), 'danach kein „Stand von“-Hinweis');

// home page: sniffing in a row is one line, an empty bowl looks empty
await pg.click('nav button[data-tab="timeline"]'); await wait(400);
const group = await pg.$$eval('.ev.group', l => l.map(x => x.textContent.replace(/\s+/g, ' ')));
check(group.length === 1 && /3× nur geschnuppert ?zusammen 1 min/.test(group[0]), `Verlauf: Schnuppern zusammengefasst (${group.join(' | ')})`);
await pg.click('.ev.group'); await wait(200);
check(await pg.$$eval('.ev-title', l => l.filter(x => /nur geschnuppert/.test(x.textContent)).length) === 3, 'Antippen zeigt die einzelnen Besuche');
check(await pg.evaluate(() => !/#e0a05e/.test(bowlPic(0, 'red', 'x')) && /#e0a05e/.test(bowlPic(.1, 'red', 'x'))), 'leere Schale ohne Futter gezeichnet');
await pg.click('nav button[data-tab="home"]'); await wait(200);
const stats = await pg.textContent('.stats3');
await pg.evaluate(() => { saveSnap(); const s = store.get('snap'); s.t = Math.max(s.t - 600000, today0() * 1000 + 1); store.set('snap', s); saveSnap = () => 0; }); await pg.close();

// second start, the board does not answer: last values at once, no changes possible
mode = 'hang'; posts = 0;
pg = await page();
const t0 = Date.now(); await pg.goto(base + '/'); await pg.waitForSelector('.stats3', { timeout: 3000 });
check(Date.now() - t0 < 1500, `zweiter Start ohne Antwort vom Board: Inhalt nach ${Date.now() - t0} ms`);
check(/Stand von/.test(await pg.textContent('#stale')), `Hinweis „${(await pg.textContent('#stale')).trim()}“`);
check(await pg.textContent('.stats3') === stats, 'letzte Werte stehen da');
await pg.click('nav button[data-tab="feeder"]'); await pg.click('[data-act="tare"]'); await wait(300);
check(posts === 0 && !open.some(r => r.request().method() === 'POST') && /noch geladen/.test(await pg.textContent('.toast')), 'Ändern wartet auf frische Werte');
mode = 'fast'; for (const r of open.splice(0)) await r.continue().catch(() => 0);
await pg.waitForFunction('live'); await wait(200);
check(await pg.isHidden('#stale'), 'frische Werte: Hinweis weg');
await pg.click('nav button[data-tab="home"]');

// values of yesterday are not today's
await pg.evaluate(() => { saveSnap(); const s = store.get('snap'); s.t -= 86400000; s.pets[0].kcal_today = 99; s.state.pets[0].g_today = 77; store.set('snap', s); saveSnap = () => 0; });
await pg.close(); mode = 'hang'; pg = await page(); await pg.goto(base + '/'); await pg.waitForSelector('.stats3');
check(await pg.evaluate('pets[0].kcal_today === 0 && state.pets[0].g_today === 0'), 'Stand von gestern: heutige Summen auf 0');
await pg.evaluate(() => { store.set('snap', { n: 1, t: Date.now(), state: { pets: 5 }, pets: 'x' }); saveSnap = () => 0; });
await pg.close(); mode = 'fast'; open = []; pg = await page(); await pg.goto(base + '/');
await pg.waitForFunction('live', null, { timeout: 5000 }).catch(() => 0);
check(await pg.isVisible('.stats3'), 'kaputter Stand im Speicher: App startet trotzdem');

// new firmware: the cached app replaces itself, once, and not while something is open
const app = () => pg.evaluate('APP');
const a0 = await app(); await fetch(base + '/__app?n=2');
await pg.evaluate(() => { sheet('<p id="offen">x</p>'); return load(); }); await wait(500);
check(await pg.isVisible('#offen') && await app() === a0, 'neue Firmware: kein Neuladen, solange ein Fenster offen ist');
await pg.evaluate(() => { closeSheet(); load(); }); await wait(1500);
const a1 = await app();
check(a1 !== a0, `neue Firmware: App hat sich selbst erneuert (${a0} → ${a1})`);
await pg.close();
// the browser cache (a context of its own: routes switch the cache off): app and photo travel once
const hits = async () => (await (await fetch(base + '/__hits')).json());
const c2 = await b.newContext({ viewport: { width: 390, height: 844 } });
let p2 = await c2.newPage(); await p2.goto(base + '/'); await p2.waitForFunction('live'); await p2.close();
const h0 = await hits(); p2 = await c2.newPage(); await p2.goto(base + '/'); await p2.waitForFunction('live');
check((await hits()).index === h0.index, 'App-Datei aus dem Browser-Cache');
await fetch(base + '/__app?n=3'); await p2.evaluate(() => load()); await wait(1500);
check(await p2.evaluate('APP') !== a1, 'neue Firmware: auch die Datei im Cache wird ersetzt');
// found by the review of 3.14: nothing old goes out, nothing typed gets lost
mode = 'fast'; pg = await page(); let hold = null, cut = false; const sent = [];
await pg.route('**/api/**', async r => {
  const u = r.request().url();
  if (r.request().method() === 'POST') sent.push(new URL(u).pathname + ' ' + r.request().postData());
  if (cut && u.endsWith('/api/events')) return r.abort();
  if (hold && hold.test(u)) await wait(1500);
  await r.fallback().catch(() => 0);
});
await pg.goto(base + '/'); await pg.waitForFunction('live'); hold = /api\/extras/;
await pg.evaluate(() => { health = { 0: { extras: [{ n: 'Alt' }], meds: { meds: [] }, litter: [], diary: null } }; tab = 'tier'; load(); });
await wait(300); await pg.evaluate(() => { const x = document.createElement('button'); x.dataset.act = 'extras-save'; document.getElementById('view').append(x); x.click(); });
await wait(200); check(!sent.some(x => x.startsWith('/api/extras')), 'Zusätze: alte Liste wird nie gesendet');
await wait(1600); check(await pg.evaluate('hOf(pets[0]).fresh === true'), 'Zusätze: nach dem Laden frei'); hold = null;

await pg.evaluate(() => { tab = 'home'; closeSheet(); });
cut = true; const a2 = await app(); await fetch(base + '/__app?n=4');
await pg.evaluate(() => { evV = undefined; fullTry = 0; return load(); }); await wait(1500);
check(await app() !== a2 && await pg.evaluate('!!store.get("snap").state'), 'voller Verlauf scheitert: App erneuert sich, Stand gespeichert'); cut = false;

await pg.waitForFunction('live'); const a3 = await app(); await fetch(base + '/__app?n=5');
await pg.route(base + '/', async r => { await wait(900); await r.continue(); });
await pg.evaluate(() => { load(); }); await wait(500);
await pg.evaluate(() => sheet('<textarea id="txt">halb getippt</textarea>')); await wait(1200);
check(await app() === a3 && await pg.isVisible('#txt'), 'Fenster während des Nachladens geöffnet: bleibt');
await pg.evaluate(() => { closeSheet(); load(); }); await wait(2500);
check(await app() !== a3, 'danach erneuert sich die App');

await fetch(base + '/__scenario'); await pg.waitForFunction('live'); await pg.evaluate(() => load());
await pg.click('nav button[data-tab="feeder"]'); await wait(400); hold = /dev=1/; sent.length = 0;
await pg.click('.devsel button:nth-child(2)'); await wait(200);
await pg.evaluate(() => { render(); const x = document.createElement('button'); x.dataset.act = 'target'; document.getElementById('view').append(x); x.click(); });
await wait(200); check(!sent.some(x => x.startsWith('/api/target')), 'Napf gewechselt: kein Zielgewicht des anderen Napfs');
await pg.waitForFunction('state.dev === 1 && !loadBusy', null, { timeout: 9000 }).catch(() => 0);
check(await pg.evaluate('state.dev === 1 && !notYet()'), 'Napf gewechselt: frei, sobald sein Stand da ist'); await pg.close();
check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
