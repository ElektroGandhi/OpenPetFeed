// Web-App-Test für 3.9 (Board 1.13): Sprache umschalten. Einstellungen → „Sprache / Language“ auf English, dann jede
// Seite und jedes Fenster besuchen und prüfen, dass kein deutscher Text mehr sichtbar ist (Umlaute und typische
// Wörter; Daten wie Tier- und Futternamen ausgenommen). Danach zurück auf Deutsch. Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// user data stays as entered: names of animals, foods, medication, supplements, diary text
const DATA = ['Milow', 'Aayla', 'Alt trocken', 'Neu trocken', 'Hund trocken', 'Vetmedin', 'Fish oil', 'test note', 'Deutsch'];
// German that must not be left: umlauts, German quotes and common words of the app
const GERMAN = /[äöüÄÖÜß„“]|\b(und|der|die|das|den|dem|nicht|noch|kein|keine|mit|von|für|bis|ist|wird|Napf|Näpfe|Tier|Tiere|Einstellungen|Gewicht|Ziel|heute|Heute|gefuttert|gefressen|Futter|Schale|Schalen|Klappe|Mahlzeit|Mahlzeiten|Tagebuch|Speichern|Abbrechen|Löschen|Ändern|Uhr|Tage|Sorte|Sorten|eintragen|Zusätze|Waage|Verlauf|Einblicke|Links|Rechts|Gestern|Katze|Hund|Kalorien|Tagesziel|Zurück|Fertig|Bearbeiten)\b/g;

const today = new Date(), iso = `${today.getFullYear()}-${String(today.getMonth() + 1).padStart(2, '0')}-${String(today.getDate()).padStart(2, '0')}`;
await fetch(base + '/__scenario');   // two feeders, Milow (cat) and Aayla (dog), calories on
await post('/api/settings', { med_on: true, wet_l: true });
await post('/api/fill', { dev: 0, on: true, can_g: 85 });
await post('/api/meds?pet=0', { pet: 0, meds: [{ name: 'Vetmedin', dose: '0.5 ml', times: ['08:00', '20:00'], every_days: 1, active: true, on_demand: false, start: iso, end: null }] });
await post('/api/extras?pet=0', { pet: 0, extras: [{ name: 'Fish oil', amount: 1, unit: 'Stück', note: '' }] });
await post('/api/diary', { pet: 0, kind: 'obs', cat: 'Erbrechen', text: 'test note' });
await post('/api/litter', { pet: 0, weight_g: 4800, kind: 'both', secs: 60 });

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
const wait = ms => pg.waitForTimeout(ms);
const tab = async t => { await pg.click(`nav button[data-tab="${t}"]`); await wait(900); };
const close = async () => { if (await pg.$('#overlay .sheet')) { await pg.click('#overlay .scrim', { position: { x: 5, y: 5 } }).catch(() => {}); await wait(300); } };
let scanned = 0;
const scan = async label => {
  const txt = await pg.evaluate(() => {
    const parts = [];
    for (const sel of ['main', '#overlay', 'nav', '.toast', '#demo']) document.querySelectorAll(sel).forEach(e => parts.push(e.textContent));
    for (const e of document.querySelectorAll('[aria-label], [placeholder], [title], [alt]'))
      for (const a of ['aria-label', 'placeholder', 'title', 'alt']) if (e.getAttribute(a)) parts.push(e.getAttribute(a));
    parts.push(document.title);
    return parts.join('\n');
  });
  let clean = txt;
  for (const d of DATA) clean = clean.split(d).join('');
  const hits = [...new Set(clean.match(GERMAN) || [])];
  const where = hits.length ? clean.split('\n').filter(l => GERMAN.test(l)).map(l => l.trim().slice(0, 140)).slice(0, 4) : [];
  GERMAN.lastIndex = 0;
  scanned++;
  check(!hits.length, `${label}: kein Deutsch${hits.length ? ` – ${hits.join(', ')} | ${where.join(' | ')}` : ''}`);
};
const sheetScan = async (sel, label) => {
  const el = await pg.$(sel);
  if (!el) { check(false, `${label}: Knopf ${sel} fehlt`); return; }
  await el.click(); await wait(500);
  await scan(label);
  await close();
};

await pg.goto(base + '/'); await wait(1200);
check(await pg.getAttribute('html', 'lang') === 'de' && /Heute/.test(await pg.textContent('nav')), 'Start auf Deutsch (html lang="de", Reiter „Heute“)');

// switch in the settings
await pg.click('#gear'); await wait(900);
check(/Sprache \/ Language/.test(await pg.textContent('main')), 'Einstellungen: Auswahl „Sprache / Language“ vorhanden');
await pg.selectOption('select[data-lang]', 'en'); await wait(1200);
let s = await board();
check(s.settings.lang === 'en', `Board speichert lang=en (${s.settings.lang})`);
check(await pg.getAttribute('html', 'lang') === 'en', 'html lang="en"');
check(/restarts/.test(await pg.textContent('main')), 'Hinweis: Display und Home Assistant nach dem Neustart des Boards');
await scan('Settings');
await sheetScan('[data-act="wifi-reset"]', 'Settings: WLAN neu (erster Tipp, Toast)');
await pg.evaluate(() => tokenSheet()); await wait(300);
await scan('Fenster Zugangsschlüssel'); await close();
await pg.click('[data-act="token-toggle"]'); await wait(800);
await scan('Settings: Zugangsschutz an');
await pg.click('[data-act="token-toggle"]'); await wait(800);
await pg.click('[data-act="learn"]'); await wait(600);
await scan('Settings: Chip anlernen läuft');
await pg.click('[data-act="learn-stop"]'); await wait(600);
await pg.click('[data-act="back"]'); await wait(500);

// home: one feeder, all animals
await tab('home');
await scan('Heute (Napf)');
await sheetScan('[data-act="quick"]', 'Fenster Schnellaktionen');
await sheetScan('button.grow.who[data-act="profile"]', 'Fenster Name und Foto');
if (await pg.$('[data-home="alle"]')) { await pg.click('[data-home="alle"]'); await wait(600); await scan('Heute (Alle Tiere)'); await pg.click('[data-home="napf"]'); await wait(400); }
else check(false, 'Umschalter Napf/Alle Tiere fehlt');

// timeline with its filters, insights with the ranges
await tab('timeline');
for (const f of ['all', 'meals', 'visits', 'refill']) { await pg.click(`[data-filter="${f}"]`); await wait(300); await scan(`Verlauf (${f})`); }
await tab('insights');
for (const r of ['1', '7', '30']) { await pg.click(`[data-range="${r}"]`); await wait(300); await scan(`Einblicke (${r} Tage)`); }

// feeder (both feeders)
await tab('feeder');
await scan('Napf 1');
await sheetScan('[data-act="tare"]', 'Napf: Waage auf null (läuft)');
await wait(7000);
await scan('Napf: nach Tara');
const dev2 = await pg.$('.devsel [data-dev="1"]');
if (dev2) { await dev2.click(); await wait(900); await scan('Napf 2'); await pg.click('.devsel [data-dev="0"]'); await wait(900); }

// animal page, its edit page and the sheets
await tab('tier');
await pg.click('[data-tierpet="0"]').catch(() => {}); await wait(800);
for (const d of await pg.$$('details')) await d.evaluate(e => { e.open = true; });
await scan('Tier');
await pg.click('[data-act="tier-edit"]'); await wait(600);
await scan('Tier bearbeiten');
await sheetScan('[data-act="body"]', 'Fenster Körper-Check');
await sheetScan('[data-act="meds"]', 'Fenster Medikamente');
await sheetScan('[data-act="extras"]', 'Fenster Zusätze extra');
await sheetScan('[data-act="pet-new"]', 'Fenster Neues Tier');
const food = await pg.$('[data-food="0"]');
if (food) {
  await food.click(); await wait(500);
  for (const d of await pg.$$('#overlay details')) await d.evaluate(e => { e.open = true; });
  await scan('Fenster Futter (eine Sorte)');
  await pg.click('[data-fmode="mix"]'); await wait(300);
  await scan('Fenster Futter (Mischung)');
  await close();
} else check(false, 'Futter-Knopf fehlt');
await pg.click('.edithead [data-act="tier-edit"]'); await wait(400);
await sheetScan('[data-act="diary-new"]', 'Fenster Auffälligkeit');
await pg.click('[data-tierpet="1"]').catch(() => {}); await wait(800);
await scan('Tier (Hund)');

// no board: the cheeky line and the banner
await fetch(base + '/__down');
await pg.evaluate(() => { langNote = 0; return load(); }); await wait(600);
await scan('ohne Verbindung (Banner)');
await fetch(base + '/__up');
await pg.evaluate(() => load()); await wait(600);

// back to German
await pg.click('#gear'); await wait(900);
await pg.selectOption('select[data-lang]', 'de'); await wait(1200);
s = await board();
const nav = await pg.textContent('nav'), main = await pg.textContent('main');
check(s.settings.lang === 'de' && await pg.getAttribute('html', 'lang') === 'de', `zurück: Board lang=de, html lang="de" (${s.settings.lang})`);
check(/Heute/.test(nav) && /Verlauf/.test(nav) && /Einstellungen/.test(main) && /Helligkeit/.test(main) && !/Brightness/.test(main), 'zurück: Reiter und Einstellungen wieder deutsch');
await pg.reload(); await wait(1200);
check(/Heute/.test(await pg.textContent('nav')) && /Einstellungen/.test(await pg.textContent('main')), 'nach Neuladen: deutsch');

check(scanned >= 30, `${scanned} Ansichten und Fenster geprüft`);
check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
