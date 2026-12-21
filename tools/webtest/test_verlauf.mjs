// Web-App-Test für 3.10.0: Verläufe. Tierseite: Gewicht mit Trend und Idealgewicht, Kalorien pro Tag gegen das Ziel,
// Klo-Besuche pro Tag; Einblicke: Rekord-Kacheln mit Datum, Klo-Kacheln und -Balken, „Verlauf seit“; Reiter Verlauf:
// Klo-Besuche in der Tageszeile. Antippen eines Balkens zeigt Datum und Wert, eines Gewichts ein Blatt. Läuft gegen den Board-Mock.
//   node test_verlauf.mjs <base> <chrome> [bilder-ordner]
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome, shots] = process.argv;
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// Milow: Kater, kastriert, träge, Körperzustand 7 (zu schwer -> Idealgewicht und Abnehmziel), Kalorien an
await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat', weight_g: 8100 });
await post('/api/cat?pet=0', { sex: 'm', neutered: true, activity: 'traege', birth: '2012-08', bcs: 7 });
await post('/api/settings', { kcal_on: true });
// 30 Tage Klo: 2..4 Besuche, Gewicht vom Klo 8,1 -> 7,8 kg mit ±150 g Rauschen, ein Tag von Hand
const now = Math.floor(Date.now() / 1000), noise = [0, 120, -90, 150, -140, 60, -30, 100, -120, 40];
for (let d = 29; d >= 0; d--) {
  const t0 = now - d * 86400 - 3600, visits = 2 + (d % 3), w = Math.round(7800 + d * 10 + noise[d % 10]);
  for (let v = 0; v < visits; v++) await post('/api/litter', { pet: 0, t: t0 - v * 600, secs: 60 + v * 20, ...(v === 0 && d % 4 !== 1 ? { weight_g: w } : {}) });
}
await post('/api/weight', { pet: 0, weight_g: 7950, t: now - 10 * 86400 });

const b = await chromium.launch({ executablePath: chrome });
const pg = await (await b.newContext({ viewport: { width: 390, height: 844 } })).newPage();
pg.on('pageerror', e => errors.push(String(e)));
const main = () => pg.textContent('main');
const go = async tab => { await pg.click(`nav button[data-tab="${tab}"]`); await pg.waitForTimeout(1200); };
await pg.goto(base + '/'); await pg.waitForTimeout(900);

await go('tier');
let h = await pg.$('[data-history]');
check(!!h, 'Tierseite: Karte „Verlauf“ da');
let tx = h ? await h.textContent() : '';
check((await pg.$$('[data-history] svg')).length === 3, 'drei Spuren: Gewicht, Kalorien, Klo');
check(/Trend/.test(tx) && /g pro Woche/.test(tx), 'Gewicht: Trend in g pro Woche');
check(/Milow nimmt ab|Milow nimmt schneller ab|Milow hält|Milow nimmt zu/.test(tx), 'Gewicht: Urteil zum Abnehmziel (Milow ist zu schwer)');
check((await pg.$$('[data-history] svg rect[fill="var(--right)"][width="8"]')).length === 1, 'ein Wert von Hand als Quadrat');
check(/ideal/.test(tx), 'Idealgewicht als Linie beschriftet');
check(/Kalorien pro Tag/.test(tx) && /Tage im Ziel/.test(tx), 'Kalorien pro Tag mit „Tage im Ziel“');
check(/Klo-Besuche/.test(tx) && /Ø Zeit pro Besuch/.test(tx), 'Klo-Besuche mit Ø Zeit');
await pg.click('[data-history] [data-wday]', { force: true }); await pg.waitForTimeout(300);   // since 3.13 a sheet (test_ausreisser)
const sheetTx = await pg.textContent('.sheet').catch(() => '');
check(/kg/.test(sheetTx) && /\d+\.\d+\./.test(sheetTx) && /zählt/.test(sheetTx), 'Gewicht antippen: Datum, Gewicht, Status (' + sheetTx.replace(/\s+/g, ' ').trim().slice(0, 60) + ')');
await pg.click('.sheet [data-act="close"]');
await pg.click('[data-history] [data-act="tip"]'); await pg.waitForTimeout(300);
const toastTx = await pg.textContent('.toast').catch(() => '');
check(/kcal/.test(toastTx) && /\d+\.\d+\./.test(toastTx), 'Balken antippen: Datum und Kalorien (' + toastTx.trim() + ')');
await pg.click('[data-hrange="14"]'); await pg.waitForTimeout(400);
check(await pg.evaluate(() => localStorage.getItem('ocf.hrange')) === '14' && (await pg.$('[data-hrange="14"].on')), 'Zeitraum 2 Wochen gewählt und gemerkt');
if (shots) await (await pg.$('[data-history]')).screenshot({ path: shots + '/verlauf_tier.png' });
await pg.click('[data-hrange="30"]'); await pg.waitForTimeout(400);
if (shots) await (await pg.$('[data-history]')).screenshot({ path: shots + '/verlauf_tier_30.png' });

await go('insights');
await pg.click('[data-range="30"]'); await pg.waitForTimeout(400);
tx = await main();
check(/Klo-Besuche pro Tag/.test(tx), 'Einblicke: Balken Klo-Besuche pro Tag');
check(/Klo-Besuche\/Tag/.test(tx) && /Verlauf seit/.test(tx), 'Einblicke: Kacheln Klo-Besuche/Tag und Verlauf seit');
check(/Größte Mahlzeit\s*\d+ g\s*am \d+\.\d+\./.test(tx), 'Einblicke: Größte Mahlzeit mit Datum');
if (shots) await pg.screenshot({ path: shots + '/verlauf_einblicke.png', fullPage: true });

await go('timeline');
tx = await main();
// any day line: right after midnight the visits "an hour ago" belong to yesterday (CI runs in UTC, 19.12. 00:17 failed)
check(/(Heute|Gestern|\d)\s*·\s*\d+× Klo/.test(tx), 'Reiter Verlauf: Klo-Besuche in der Tageszeile');

// English: no German left in the history card
await post('/api/settings', { lang: 'en' });
await pg.goto(base + '/'); await pg.waitForTimeout(1200);
await go('tier');
tx = await (await pg.$('[data-history]')).textContent();
check(/Calories per day/.test(tx) && /per week/.test(tx) && !/Woche|Kalorien|Besuch|Klo|Gewicht/.test(tx), 'Englisch: Verlauf ohne deutsche Wörter');
await post('/api/settings', { lang: 'de' });

check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
