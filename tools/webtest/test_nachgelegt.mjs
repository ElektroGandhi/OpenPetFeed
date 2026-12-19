// Web-App-Test für 3.11.0: Nachlegen über den Tag. Ein Nachfüll-Eintrag zeigt, was hineinkam (je Schale, mit kcal)
// und was das Tier bis dahin gefressen hatte; Klappe auf ohne Futter heißt nicht mehr „aufgefüllt“. Startseite:
// „Heute 1× nachgelegt“ gegen das Tagesziel und „Bis zum Tagesziel“. Reiter Verlauf: gefressene kcal in der Tageszeile.
// Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat', weight_g: 7700 });
await post('/api/cat?pet=0', { sex: 'm', neutered: true, activity: 'traege', birth: '2012-08', bcs: 7 });
await post('/api/settings', { kcal_on: true });
await post('/api/food', { dev: 0, bowl: 0, kcal: 101, name: 'Nassfutter', since: 1 });
await post('/api/food', { dev: 0, bowl: 1, kcal: 395, name: 'Trockenfutter', since: 1 });
// a day like 19.12.: refill in the morning, two meals, later the lid opened by hand without adding food.
// All after today's midnight, also when the test runs just after it (CI in UTC).
const now = Math.floor(Date.now() / 1000), d0 = new Date(); d0.setHours(0, 0, 0, 0);
const t0 = Math.floor(d0.getTime() / 1000) + 30, step = Math.max(5, Math.min(1800, Math.floor((now - t0 - 30) / 6)));
const ev = (i, e) => post('/__event', { t: t0 + i * step, dev: 0, secs: 60, ...e });
await ev(1, { action: 5, l_from: 0, l_to: 93.5, r_from: 2.3, r_to: 28.9, chip: '' });
await ev(2, { action: 1, l_from: 93.5, l_to: 50.5, r_from: 28.9, r_to: 24.6 });
await ev(3, { action: 1, l_from: 50.5, l_to: 10.5, r_from: 24.6, r_to: 10.8 });
await ev(4, { action: 5, l_from: 10.5, l_to: 10.5, r_from: 10.8, r_to: 10.8, chip: '' });

const b = await chromium.launch({ executablePath: chrome });
const pg = await (await b.newContext({ viewport: { width: 390, height: 844 } })).newPage();
pg.on('pageerror', e => errors.push(String(e)));
const main = () => pg.textContent('main');
const go = async tab => { await pg.click(`nav button[data-tab="${tab}"]`); await pg.waitForTimeout(1200); };
await pg.goto(base + '/'); await pg.waitForTimeout(1500);

let tx = await main();
check(/Heute 1× nachgelegt\s*121 g ≈ 202 kcal\s*\d+ % des Tagesziels/.test(tx), 'Startseite: „Heute 1× nachgelegt: 121 g ≈ 202 kcal (… % des Tagesziels)“');
check(/Bis zum Tagesziel\s*(noch \d+ kcal|erreicht)/.test(tx), 'Startseite: „Bis zum Tagesziel“');

await go('timeline');
tx = await main();
check(/Nachgelegt\s*L \+94 g · R \+27 g · ≈ 202 kcal · jetzt L 94 g · R 29 g/.test(tx), 'Verlauf: Nachfüllen zeigt, was hineinkam, mit kcal und dem Stand danach');
check(/Milow hatte bis dahin \d+ kcal von \d+ kcal/.test(tx), 'Verlauf: was Milow bis zum Nachfüllen gefressen hatte');   // the mock's own meals may fall before it, depending on the hour
check(await pg.$$eval('.ev-g', els => els.some(x => x.textContent.trim() === '+121 g')), 'Verlauf: rechts „+121 g“');
check(/Klappe von Hand geöffnet\s*nichts nachgelegt/.test(tx) && !/Napf aufgefüllt/.test(tx), 'Verlauf: Klappe auf ohne Futter heißt nicht „aufgefüllt“');
check(/Milow hatte bis dahin [1-9]\d* kcal/.test(tx), 'Verlauf: beim zweiten Öffnen hat Milow schon gefressen');
check(/(Heute|Gestern|\d)\s*·\s*\d+ von \d+ kcal/.test(tx), 'Verlauf: gefressene kcal gegen das Ziel in der Tageszeile');

await post('/api/settings', { lang: 'en' });
await pg.goto(base + '/'); await pg.waitForTimeout(1500);
await go('home');   // the app reopens the last tab
tx = await main();
const de = tx.match(/nachgelegt|Tagesziel|Bis zum|noch \d/g);
check(/Refilled 1× today/.test(tx) && /To the daily goal/.test(tx) && !de, 'Englisch: Startseite ohne deutsche Wörter' + (de ? ' (' + de.join(', ') + ')' : ''));
await go('timeline');
tx = await main();
check(/Refilled/.test(tx) && /Lid opened by hand/.test(tx) && /had eaten/.test(tx) && !/Nachgelegt|hatte bis dahin|nichts/.test(tx), 'Englisch: Verlauf ohne deutsche Wörter');
await post('/api/settings', { lang: 'de' });

check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
