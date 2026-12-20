// Web-App-Test für 3.4.0: Füllziel aus dem Tagesziel. Nass-Schale = eine Dose, Trocken-Schale = der Rest des
// Tagesziels in Gramm; der Napf-Hub schickt beides als Zielgewicht an den Napf (LEDs). Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const get = async path => (await fetch(base + path)).json();
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// Milow: 8 kg, Tagesziel von Hand 232 kcal; links Nassfutter 101 kcal/100 g, rechts trocken 395 kcal/100 g
await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat' });
await post('/api/cat?pet=0', { weight_g: 8000, goal_set: 232 });
await post('/api/settings', { kcal_on: true, wet_l: true, wet_r: false });
await post('/api/food', { dev: 0, bowl: 0, kcal: 101, name: 'Cosma Nature' });
await post('/api/food', { dev: 0, bowl: 1, kcal: 395, name: 'Smilla + Kattovit' });

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
const tab = async t => { await pg.click(`nav button[data-tab="${t}"]`); await pg.waitForTimeout(700); };
await pg.goto(base + '/'); await pg.waitForTimeout(900);
await tab('feeder');
check(await pg.getAttribute('[data-fillon="0"]', 'aria-checked') === 'false' && await pg.isVisible('.stepper'),
      'Napf: Füllziel ab Werk aus, Zielgewicht von Hand (Stepper) sichtbar');
await pg.click('[data-fillon="0"]'); await pg.waitForTimeout(900);
let f = await get('/api/fill?dev=0'), st = await get('/api/state?dev=0');
let t = (await pg.textContent('[data-fill="0"]')).replace(/\s+/g, ' ');
check(f.on && f.ok && f.wet_g === 70 && f.wet_kcal === 71 && f.dry_g === 41 && f.dry_kcal === 162,
      `Board: Dose 70 g = 71 kcal, Rest 161 kcal = 41 g trocken (162 kcal) (${JSON.stringify(f)})`);
check(st.target_l === f.wet_now && st.target_r === f.dry_now && f.wet_now <= 70 && f.dry_now <= 41 && f.eaten_kcal >= 0,
      `Zielgewichte am Napf = was vom Tag übrig ist: ${st.target_l}/${st.target_r} g (Plan 70/41, heute gefressen ${f.eaten_kcal} kcal)`);
check(/Jetzt in den Schalen/.test(t) && /Tagesplan Links · Nass\s*1 Dose · 70 g · 71 kcal/.test(t) && /Tagesplan Rechts · Trocken\s*41 g · 162 kcal/.test(t) && /Tagesziel Milow: 232 kcal/.test(t) && /LEDs/.test(t)
      && !(await pg.isVisible('.stepper')), `App: Aufteilung, Tagesziel und LED-Hinweis, kein Stepper (${t.slice(0, 220)})`);
await pg.fill('[data-fillcan="0"]', '85'); await pg.press('[data-fillcan="0"]', 'Tab'); await pg.waitForTimeout(900);
f = await get('/api/fill?dev=0');
check(f.can_g === 85 && f.wet_kcal === 86 && f.dry_g === 37, `Dose 85 g: 86 kcal nass, 37 g trocken (${f.can_g}, ${f.wet_kcal}, ${f.dry_g})`);
await tab('home'); await pg.evaluate(() => { got = {}; return load(); });   // as if a minute had passed (fill at most once a minute) await pg.waitForTimeout(700);
const hm = (await pg.textContent('main')).replace(/\s+/g, ' ');
check(/Links · Tagesplan 85 g/.test(hm) && /Rechts · Tagesplan 37 g/.test(hm) && !/Ziel \d/.test(hm), `Startseite: fester Tagesplan statt wanderndem Ziel (${(hm.match(/Links ·[^R]*/) || [''])[0]})`);
await tab('tier');
check(/Jetzt nachlegen/.test(await pg.textContent('main')), 'Tier-Anzeige: „Jetzt nachlegen …“');
// 1.10.5: Milow hat sein Tagessoll gefressen (Dose leer, Trocken leer) -> beide Ziele 0, nichts nachlegen
await post('/__event', { t: Math.round(Date.now() / 1000) - 30, dev: 0, action: 1, secs: 300, l_from: 85, l_to: 0, r_from: 60, r_to: 0, chip: '' });
await pg.evaluate(() => load()); await pg.waitForTimeout(900);
f = await get('/api/fill?dev=0'); st = await get('/api/state?dev=0');
check(f.wet_now === 0 && f.dry_now === 0 && st.target_l === 0 && st.target_r === 0, `Tagessoll gefressen: Ziele 0/0, die LEDs fordern nichts mehr (${f.wet_now}/${f.dry_now}, ${f.eaten_kcal} kcal)`);
check(/Jetzt nachlegen\s*nichts – genug in den Schalen/.test(await pg.textContent('main')), 'Tier-Anzeige: „Jetzt nachlegen: nichts“');
await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(400);
check(await pg.isVisible('[data-foodcard="0"] [data-fill="0"]'), 'Bearbeiten: Füllziel-Karte beim Futter von Napf 1');
// beide Schalen Nassfutter: kein Plan, die App sagt warum
await post('/api/settings', { wet_r: true });   // on another phone: this one sees it within a minute
await pg.evaluate(() => { got = {}; }); await tab('feeder');
check(/Noch nicht möglich: eine Schale als Nassfutter markieren/.test(await pg.textContent('[data-fill="0"]')), 'beide Schalen nass: Hinweis statt Plan');
await post('/api/settings', { wet_r: false });
// ausschalten: Stepper wieder da
await pg.evaluate(() => load()); await pg.waitForTimeout(700);
await pg.click('[data-fillon="0"]'); await pg.waitForTimeout(900);
check(!(await get('/api/fill?dev=0')).on && await pg.isVisible('.stepper'), 'aus: Zielgewicht wieder von Hand');
// 1.10.4: nachgelegt während Milow die Klappe offen hatte – Board markiert (refill 1 = links, 4 = links geschätzt)
await post('/__event', { t: Math.round(Date.now() / 1000) - 60, dev: 0, action: 1, secs: 120, l_from: 70, l_to: 50, r_from: 41, r_to: 41, chip: '', refill: 1 | 4 });
await pg.evaluate(() => load()); await pg.waitForTimeout(900);
await tab('timeline');
check(/nachgelegt während des Besuchs – Menge geschätzt \(Füllziel\)/.test(await pg.textContent('main')), 'Verlauf: Besuch mit Nachlegen ist markiert (geschätzt)');
await tab('tier');
check(/Heute wurde während eines Besuchs nachgelegt/.test(await pg.textContent('main')), 'Tier-Seite: Hinweis auf geschätzte Werte heute');
// 1.10.1: Display drehen aus der App (Einstellungen)
await pg.click('#gear'); await pg.waitForTimeout(700);
await pg.click('[data-toggle="display_flip"]'); await pg.waitForTimeout(700);
check((await get('/api/settings')).display_flip === true && await pg.getAttribute('[data-toggle="display_flip"]', 'aria-checked') === 'true', 'Einstellungen: Display um 180° drehen geht ans Board');
await pg.click('[data-act="back"]'); await pg.waitForTimeout(300);
// Demo: dieselbe Rechnung ohne Board
const d = await b.newContext({ viewport: { width: 390, height: 844 } });
const dp = await d.newPage();
dp.on('pageerror', e => errors.push(String(e)));
await dp.goto(base + '/index.html?demo'); await dp.waitForTimeout(900);
await dp.click('nav button[data-tab="feeder"]'); await dp.waitForTimeout(500);
check(await dp.isVisible('[data-fillon]'), 'Demo: Füllziel-Karte auf der Napf-Seite');
check(!errors.length, 'Seitenfehler: ' + (errors.join('; ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
