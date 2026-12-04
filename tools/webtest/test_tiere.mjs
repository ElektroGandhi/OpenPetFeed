// Web-App-Test für 1.5.0: Tiere getrennt von den Näpfen (anlegen, löschen, Chips zuordnen), Kalorien-Schalter,
// Futter je Napf mit Verlauf (Wechsel mit Datum, falschen Eintrag löschen), kcal einer Mahlzeit mit dem Futter des
// Napfs zur Mahlzeit-Zeit, Seite „Alle“ ab zwei Tieren mit Urteil, Aussehen Katze/Hund/gemischt (Kontrast,
// Tippflächen, hell und dunkel). Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };
const b = await chromium.launch({ executablePath: chrome });
const AUDIT = () => {   // same rules as test_app.mjs: text contrast >= 4.5:1 (large 3:1), touch targets >= 44 px
  const rgb = c => (c.match(/[\d.]+/g) || []).map(Number);
  const lum = ([r, g, b]) => [r, g, b].map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; })
    .reduce((a, v, i) => a + v * [0.2126, 0.7152, 0.0722][i], 0);
  const bgOf = el => { for (; el; el = el.parentElement) { const c = rgb(getComputedStyle(el).backgroundColor); if (c.length === 3 || c[3] > 0.5) return c.slice(0, 3); } return [255, 255, 255]; };
  const low = [], small = [];
  let texts = 0;
  for (const el of document.querySelectorAll('#view *, nav *, .sheet *')) {
    const r = el.getBoundingClientRect();
    if (!r.width || !r.height || getComputedStyle(el).visibility === 'hidden') continue;
    if ([...el.childNodes].some(n => n.nodeType === 3 && n.textContent.trim())) {
      texts++;
      const [a, c] = [lum(rgb(getComputedStyle(el).color)), lum(bgOf(el))].sort((x, y) => y - x), ratio = (a + 0.05) / (c + 0.05);
      const fs = parseFloat(getComputedStyle(el).fontSize), big = fs >= 24 || (fs >= 18.66 && +getComputedStyle(el).fontWeight >= 700);
      if (ratio < (big ? 3 : 4.5) && !el.closest('svg')) low.push(`${el.textContent.trim().slice(0, 30)} (${ratio.toFixed(2)})`);
    }
    if (el.matches('button, a, input:not([type=file]), select, label.btn, .chip') && (r.height < 43.5 || r.width < 43.5) && !el.closest('details:not([open])'))
      small.push(`${el.tagName.toLowerCase()} "${(el.textContent || el.getAttribute('aria-label') || '').trim().slice(0, 20)}" ${Math.round(r.width)}x${Math.round(r.height)}`);
  }
  return { low, small, texts, overflow: document.documentElement.scrollWidth - innerWidth };
};
const audit = async (pg, label) => {
  const a = await pg.evaluate(AUDIT);
  check(!a.low.length && !a.small.length && a.overflow <= 0 && a.texts > 10,
        `${label}: Kontrast >= 4,5:1 bei ${a.texts} Texten, Tippflächen >= 44 px, kein seitliches Scrollen${a.overflow > 0 ? ' (' + a.overflow + ' px)' : ''}` +
        `${a.low.length ? ' ' + a.low.slice(0, 3).join('; ') : ''}${a.small.length ? ' ' + a.small.slice(0, 3).join('; ') : ''}`);
};
const pad = v => String(v).padStart(2, '0');
const localInput = d => `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}`;

// 1) Ein Napf, frisches Board: Tier anlegen, Kalorien-Schalter, Futter mit Verlauf, Tagesziel, Hund, zweites Tier
{
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  const tab = async t => { await pg.click(`nav button[data-tab="${t}"]`); await pg.waitForTimeout(350); };
  const main = () => pg.textContent('main');
  const edit = async () => { if (!(await pg.$('.edithead'))) { await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300); } };
  await pg.goto(base + '/'); await pg.waitForTimeout(900);
  await tab('home');
  check(!(await pg.$('[data-act="food-setup"]')) && !/kcal/.test(await main()), 'Kalorien aus (ab Werk): Startseite ohne Kalorien und ohne „Futter eintragen“');
  await tab('tier');
  check(!(await pg.$('[data-food]')) && await pg.isVisible('[data-act="pet-new"]'), 'Reiter Tier ohne Tier: keine Futterauswahl, „Tier hinzufügen“');
  // Tier anlegen
  await pg.click('[data-act="pet-new"]'); await pg.waitForTimeout(200);
  await pg.fill('#nm', 'Mimi'); await pg.click('[data-act="save-name"]'); await pg.waitForTimeout(900);
  let s = await board();
  check(s.pets[0] && s.pets[0].name === 'Mimi' && s.pets[0].species === 'cat', `Tier angelegt: ${JSON.stringify(s.pets[0] && { name: s.pets[0].name, species: s.pets[0].species })}`);
  check(await pg.isVisible('[data-petcard="0"]') && /Gewicht/.test(await pg.textContent('[data-petcard="0"]')) && !(await pg.$('[data-pet="weight"]')) && !/Tagesbedarf/.test(await main()),
        'Tierkarte: Gewicht nur als Anzeige, ohne Tagesbedarf (Kalorien aus), keine Eingabefelder');
  check(/frisst an: Napf 1/.test(await pg.textContent('[data-petcard="0"]')), 'Tierkarte: „frisst an: Napf 1“ (einziges Tier, Mahlzeiten ohne Chip)');
  await edit();
  check(await pg.isVisible('[data-pet="weight"][data-p="0"]') && await pg.getAttribute('[data-prof="weight_auto"][data-p="0"]', 'aria-checked') === 'true',
        'Bearbeiten: Gewicht von Hand, „automatisch vom Katzenklo“ ab Werk an');
  check(await pg.getAttribute('[data-toggle="kcal_on"]', 'aria-checked') === 'false' && !(await pg.$('[data-food]')), 'Gesundheit: Kalorien aus, keine Futterauswahl');
  // Kalorien einschalten
  await pg.click('[data-toggle="kcal_on"]'); await pg.waitForTimeout(900);
  s = await board();
  check(s.settings.kcal_on === true && await pg.isVisible('[data-food="0"]') && await pg.getAttribute('[data-act="goal-auto"][data-p="0"]', 'aria-checked') === 'true'
        && !(await pg.$('[data-pet="goal"]')), 'Kalorien an: Board-Schalter an, Futter je Schale, Tagesziel automatisch (ab Werk)');
  await tab('home');
  check(await pg.isVisible('[data-act="food-setup"]'), 'ohne Futter: Startseite bittet um „Futter eintragen“');
  await pg.click('[data-act="food-setup"]'); await pg.waitForTimeout(400);
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  let sh = await pg.textContent('.sheet');
  check(/Noch keine eigene Sorte/.test(sh) && await pg.$$eval('[data-guide]', l => l.map(x => x.textContent)).then(t => t.length === 2 && /375 kcal/.test(t[0]) && /77 kcal/.test(t[1])),
        'Futter-Fenster ohne Datenbank: Meine Sorten leer, Richtwerte Katze trocken 375 / nass 77');
  const box = id => pg.$eval(id, e => e.getBoundingClientRect().top);
  check(await pg.$eval('.sheet', e => e.getBoundingClientRect().top >= 0 && e.scrollHeight >= e.clientHeight), 'Fenster ragt nicht über den Bildschirm (scrollt innen)');
  await pg.click('summary:has-text("Bestandteile von der Packung")'); await pg.click('summary:has-text("früher")'); await pg.waitForTimeout(100);
  await pg.focus('#fn');
  check(await pg.$eval('.sheet', e => e.getBoundingClientRect().top >= 0) && await pg.$eval('#fn', e => { const r = e.getBoundingClientRect(); return r.top >= 0 && r.bottom <= innerHeight; }),
        'alles aufgeklappt: Fenster bleibt im Bildschirm, das Namensfeld ist sichtbar');
  check(await box('#fn') < await box('[data-guide="0"]') && await box('#fn') < await box('[data-act="food-own"]'), 'Name steht direkt über kcal und Speichern, vor den Richtwerten');
  await pg.fill('#fn', 'Trocken Huhn'); await pg.fill('#fk', '390');
  await pg.click('[data-act="food-own"]'); await pg.waitForTimeout(800);
  s = await board();
  check(s.food[0].length === 1 && s.food[0][0].kcal === 390 && s.food[0][0].name === 'Trocken Huhn' && s.sorts.length === 1 && s.sorts[0].name === 'Trocken Huhn',
        `neue Sorte: links eingefüllt und in Meine Sorten gemerkt (${JSON.stringify(s.sorts)})`);
  await pg.click('[data-food="1"]'); await pg.waitForTimeout(300);
  check(/Trocken Huhn/.test(await pg.textContent('[data-sort="0"]')), 'Meine Sorten zeigt die gemerkte Sorte');
  await pg.click('summary:has-text("Bestandteile von der Packung")'); await pg.waitForTimeout(100);
  await pg.fill('#fn', 'Nassfutter Huhn');
  for (const [id, v] of [['pp', '11'], ['pf', '5'], ['pi', '0,5'], ['pa', '2'], ['pw', '80']]) await pg.fill('#' + id, v);
  await pg.waitForTimeout(100);
  check(await pg.inputValue('#fk') === '86' && /86 kcal/.test(await pg.textContent('#fcalc')),
        'eigenes Futter: aus 11 % Protein, 5 % Fett, 0,5 % Faser, 2 % Asche, 80 % Feuchte -> 86 kcal/100 g (FEDIAF)');
  await pg.click('[data-act="food-own"]'); await pg.waitForTimeout(800);
  s = await board();
  check(s.food[1].length === 1 && s.food[1][0].kcal === 86 && s.food[1][0].name === 'Nassfutter Huhn' && s.sorts.length === 2, 'eigenes Futter rechts am Board gespeichert, 2 Sorten gemerkt');
  // ein Tipp auf eine gemerkte Sorte reicht
  await pg.click('[data-food="1"]'); await pg.waitForTimeout(300);
  await pg.click('[data-sort="0"]'); await pg.waitForTimeout(800);
  s = await board();
  check(s.food[1][s.food[1].length - 1].name === 'Trocken Huhn', 'ein Tipp auf „Trocken Huhn“ füllt rechts ein');
  // Mischung: höchstens 4 Sorten, zusammen 100 %, kcal nach Gewichtsanteil
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  await pg.click('[data-fmode="mix"]'); await pg.waitForTimeout(150);
  await pg.selectOption('[data-mixsel="0"]', '0'); await pg.selectOption('[data-mixsel="1"]', '1');
  await pg.fill('[data-mixpct="0"]', '60'); await pg.fill('[data-mixpct="1"]', '30'); await pg.waitForTimeout(100);
  check(/Zusammen 90 %/.test(await pg.textContent('#mixsum')), 'Mischung: Summe 90 % wird angemahnt');
  const before = (await board()).food[0].length;
  await pg.click('[data-act="food-mix"]'); await pg.waitForTimeout(500);
  check((await board()).food[0].length === before, 'Mischung mit 90 % wird nicht gespeichert');
  await pg.fill('[data-mixpct="1"]', '40'); await pg.waitForTimeout(100);
  check(/268,4 kcal/.test(await pg.textContent('#mixsum')), `Mischung 60 % × 390 + 40 % × 86 = 268,4 kcal (${await pg.textContent('#mixsum')})`);
  for (let i = 0; i < 2; i++) { await pg.click('[data-mixadd]'); await pg.waitForTimeout(100); }
  check(await pg.$$eval('[data-mixsel]', l => l.length) === 4 && !(await pg.$('[data-mixadd]')), 'Mischung: höchstens 4 Sorten');
  await pg.click('[data-mixdel="3"]'); await pg.click('[data-mixdel="2"]'); await pg.waitForTimeout(100);
  await pg.click('[data-act="food-mix"]'); await pg.waitForTimeout(800);
  s = await board();
  const mx = s.food[0][s.food[0].length - 1];
  check(mx.kcal === 268.4 && /^Mix: \S.*\S 60 % \+ \S.*\S 40 %$/.test(mx.name) && !/  /.test(mx.name) && new TextEncoder().encode(mx.name).length <= 39, `Mischung eingefüllt: ${JSON.stringify(mx)}`);
  // Sorte aus Meine Sorten löschen (zweimal tippen), der Verlauf bleibt
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  await pg.click('[data-fmode="one"]'); await pg.waitForTimeout(150);
  await pg.click('[data-sortdel="1"]'); await pg.waitForTimeout(300);
  check((await board()).sorts.length === 2, 'Sorte löschen: erster Tipp löscht noch nichts');
  await pg.click('[data-sortdel="1"]'); await pg.waitForTimeout(700);
  s = await board();
  check(s.sorts.length === 1 && s.food[1].some(f => f.name === 'Nassfutter Huhn'), 'zweiter Tipp: Sorte weg, Futterverlauf rechts unverändert');
  await pg.click('.sheet [data-act="close"]'); await pg.waitForTimeout(150);
  // Futterverlauf: Wechsel mit Datum in der Vergangenheit, dann den falschen Eintrag löschen (zweimal tippen)
  const past = new Date(); past.setDate(past.getDate() - 3); past.setHours(8, 0, 0, 0);
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  await pg.click('summary:has-text("früher")'); await pg.waitForTimeout(100);
  await pg.fill('#fsince', localInput(past));
  await pg.click('[data-guide="0"]'); await pg.waitForTimeout(1500);   // the refresh after saving must be done before the first tap
  s = await board();
  const since = Math.round(past.getTime() / 1000);
  check(s.food[0].length === 3 && s.food[0][0].since === since && s.food[0][0].name === 'Richtwert trocken' && s.food[0][1].since > since,
        `Futterwechsel mit Datum (vor 3 Tagen, 8 Uhr) einsortiert: ${s.food[0].map(f => f.since).join(', ')}`);
  const rows = await pg.$$eval('[data-fdel^="0:"]', l => l.length);
  const dstr = past.toLocaleDateString('de-DE', { day: 'numeric', month: 'numeric', year: 'numeric' });
  check(rows === 3 && (await main()).includes(`seit ${dstr}, 08:00 Uhr`) && /jetzt/.test(await main()), `Verlauf links zeigt 3 Einträge, einer „seit ${dstr}, 08:00 Uhr“`);
  await pg.click(`[data-fdel="0:${since}"]`); await pg.waitForTimeout(400);
  check((await board()).food[0].length === 3 && /Nochmal tippen/.test(await pg.textContent(`[data-fdel="0:${since}"]`)), 'Löschen: erster Tipp löscht noch nichts');
  await pg.click(`[data-fdel="0:${since}"]`); await pg.waitForTimeout(800);
  s = await board();
  check(s.food[0].length === 2 && s.food[0][0].since !== since, 'Löschen: zweiter Tipp entfernt den Eintrag am Board');
  // Tagesziel
  await edit();
  await pg.fill('[data-pet="weight"][data-p="0"]', '4,5'); await pg.press('[data-pet="weight"][data-p="0"]', 'Tab'); await pg.waitForTimeout(600);
  await pg.selectOption('[data-pet="factor"][data-p="0"]', '120'); await pg.waitForTimeout(700);
  s = await board();
  check(s.pets[0].weight_g === 4500 && s.pets[0].factor_pct === 120 && s.pets[0].goal === 260, `Gewicht 4,5 kg, × 1,2 -> Ziel ${s.pets[0].goal} kcal (70 × 4,5^0,75 × 1,2 = 260)`);
  await tab('home');
  check(/von 260 kcal/.test(await main()), 'Startseite: Kalorien heute und Tagesziel');
  await tab('timeline');
  check(/· \d+ kcal/.test(await main()), 'Verlauf: kcal je Mahlzeit');
  await tab('insights');
  check(/Ø Kalorien pro Tag/.test(await main()), 'Einblicke: Kalorien-Kachel');
  // Hund: Aussehen und Richtwerte wechseln
  await tab('tier');
  await edit();
  await pg.click('[data-species="dog"][data-p="0"]'); await pg.waitForTimeout(900);
  s = await board();
  check(s.pets[0].species === 'dog' && await pg.getAttribute('html', 'data-look') === 'dog' && (await pg.title()) === 'OpenDogFeed', 'Hund gewählt: Board, Hunde-Look, Titel');
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  check(/347 kcal/.test(await pg.textContent('[data-guide="0"]')) && /90 kcal/.test(await pg.textContent('[data-guide="1"]')), 'Hund: Richtwerte trocken 347 / nass 90');
  await pg.click('.sheet [data-act="close"]'); await pg.waitForTimeout(150);
  await pg.click('#gear'); await pg.waitForTimeout(600);
  await pg.click('[data-act="pair"]'); await pg.waitForTimeout(500);
  check((await board()).log.includes('pair') && /Koppeln läuft/.test(await main()), 'Einstellungen: weiteren Napf koppeln öffnet das Koppeln am Board');
  await pg.click('[data-act="back"]'); await pg.waitForTimeout(400);
  // zweites Tier (Katze): gemischter Look, „Alle Tiere“ erscheint unter „Heute“; löschen mit zwei Tipps
  await tab('home');
  check(!(await pg.isVisible('[data-home="alle"]')), 'ein Tier: kein Umschalter „Alle Tiere“');
  await tab('tier');
  await edit();   // Bearbeiten: Reiter je Tier und „+ Tier“
  await pg.click('[data-act="pet-new"] >> nth=0'); await pg.waitForTimeout(200);
  await pg.click('[data-newsp="cat"]');
  check(await pg.getAttribute('#nm', 'placeholder') === 'Milow', 'neues Tier: Feld zeigt den Standardnamen Milow (Katze)');
  await pg.click('[data-newsp="dog"]');
  check(await pg.getAttribute('#nm', 'placeholder') === 'Aayla', 'Hund gewählt: Standardname Aayla');
  await pg.click('[data-newsp="cat"]'); await pg.click('[data-act="save-name"]'); await pg.waitForTimeout(900);
  s = await board();
  check(s.pets[1] && s.pets[1].name === 'Milow' && s.pets[1].species === 'cat' && await pg.getAttribute('html', 'data-look') === 'mix',
        'zweites Tier ohne Namen (Katze) heißt Milow: gemischter Look');
  await tab('home');
  check(await pg.isVisible('[data-home="alle"]'), 'zwei Tiere: „Heute“ hat den Umschalter „Alle Tiere“');
  await tab('tier');
  await pg.click('[data-tierpet="1"]'); await pg.waitForTimeout(500);
  await edit();
  await pg.click('[data-act="pet-del"][data-p="1"]'); await pg.waitForTimeout(400);
  check((await board()).pets[1], 'Tier löschen: erster Tipp löscht noch nichts');
  await pg.click('[data-act="pet-del"][data-p="1"]'); await pg.waitForTimeout(900);
  s = await board();
  await tab('home');
  check(!s.pets[1] && s.log.includes('pet_delete') && !(await pg.isVisible('[data-home="alle"]')) && await pg.getAttribute('html', 'data-look') === 'dog',
        'zweiter Tipp: Milow gelöscht, „Alle Tiere“ wieder weg, Hunde-Look');
  await tab('tier');
  // Kalorien wieder aus: nirgends Kalorien oder Futterauswahl
  await edit();
  await pg.click('[data-toggle="kcal_on"]'); await pg.waitForTimeout(900);
  check((await board()).settings.kcal_on === false && !(await pg.$('[data-food]')) && !(await pg.$('[data-pet="goal"]')), 'Kalorien aus: Futter und Tagesziel verschwinden');
  let none = true;
  for (const t of ['home', 'timeline', 'insights']) { await tab(t); if (/kcal|Kalorien/.test(await main())) none = false; }
  check(none, 'Kalorien aus: Startseite, Verlauf und Einblicke ohne kcal');
  await ctx.close();
}

// 2) Zwei Näpfe, Milow und Aayla (Mock-Szenario): Seite „Alle“, Urteil, kcal mit dem Futter des Napfs zur Mahlzeit-Zeit
await fetch(base + '/__scenario');
{
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
  const pg = await ctx.newPage();
  const edit = async () => { if (!(await pg.$(".edithead"))) { await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300); } };
  pg.on('pageerror', e => errors.push(String(e)));
  const tab = async t => { await pg.click(`nav button[data-tab="${t}"]`); await pg.waitForTimeout(400); };
  await pg.goto(base + '/'); await pg.waitForTimeout(1000);
  const labels = await pg.$$eval('.devsel button', l => l.map(x => x.textContent.trim()));
  check(labels.join('|') === 'Milow & Aayla|Aayla', `Napf-Auswahl nach den Tieren dort: ${labels.join(' / ')}`);
  check(await pg.getAttribute('html', 'data-look') === 'mix' && await pg.$$eval('.pet-head .avs .avatar', l => l.length) === 2,
        'Katze + Hund: gemischter Look, Startseite von Napf 1 zeigt beide Tiere');
  check(await pg.isVisible('[data-home="alle"]'), 'zwei Tiere: „Heute“ hat den Umschalter „Alle Tiere“');
  await pg.click('[data-home="alle"]'); await pg.waitForTimeout(400);
  const milow = await pg.textContent('[data-allpet="0"]'), aayla = await pg.textContent('[data-allpet="1"]'), all = await pg.textContent('main');
  check(/110 kcal von 227 kcal/.test(milow) && /390 kcal von 979 kcal/.test(aayla), 'Alle: kcal heute je Tier (Milow 110 = 40 + 40 + 30, Aayla 390 = 40 an Napf 1 + 350)');
  check(/im empfohlenen Bereich/.test(milow) && /frisst mehr als empfohlen/.test(aayla), 'Alle: Urteil 7 Tage (Milow 240 von 227 kcal im Bereich, Aayla 1260 von 979 mehr)');
  check(/Ø am Tag60 g · 240 kcal/.test(milow.replace(/\s+/g, '')) || /60 g · 240 kcal/.test(milow), 'Alle: Ø g und kcal am Tag aus ganzen Tagen');
  check(/Wer frisst mehr/.test(all) && /Aayla\s*\d+ %/.test(all) && /Fremde Tiere \(7 Tage\)\s*1×/.test(all), 'Alle: Anteil je Tier und ein fremder Besuch');
  check(/Heute nacheinander/.test(all) && await pg.$$eval('main .ev', l => l.length) === 5, 'Alle: heutige Mahlzeiten aller Näpfe (5)');
  check(/zuletzt um \d\d:\d\d Uhr an Napf 1/.test(milow) && /Frisst am liebsten/.test(milow), 'Alle: letzte Mahlzeit mit Napf, Lieblingszeit');
  // kcal je Mahlzeit: Napf 1 links 400 kcal/100 g, ab 70 % von heute 300 -> 10 g = 40 bzw. 30 kcal; Napf 2: 350
  await tab('timeline');
  const today1 = await pg.$$eval('.day + section.card', l => [...l[0].querySelectorAll('.ev')].map(x => x.textContent.replace(/\s+/g, ' ')));
  const k1 = today1.map(t => (t.match(/(Milow|Aayla) hat gefuttert/) || [])[1] + ' ' + (t.match(/· (\d+) kcal/) || [])[1]);
  check(k1.join(', ') === 'Milow 30, Aayla 40, Milow 40, Milow 40', `Napf 1 heute: kcal mit dem Futter zur Mahlzeit-Zeit (${k1.join(', ')})`);
  await pg.click('.devsel button[data-dev="1"]'); await pg.waitForTimeout(900);
  const today2 = await pg.$$eval('.day + section.card', l => [...l[0].querySelectorAll('.ev')].map(x => x.textContent.replace(/\s+/g, ' ')));
  check(today2.length === 1 && /Aayla hat gefuttert.*· 350 kcal/.test(today2[0]), `Napf 2: Aayla 100 g mit dem Futter von Napf 2 = 350 kcal (${today2[0]})`);
  // Chip zuordnen und wieder entfernen (seit 3.0 in den Einstellungen)
  await pg.click('#gear'); await pg.waitForTimeout(700);
  check(/Chip …0C0C0C/.test(await pg.textContent('main')), 'unbekannter Chip steht unter „Chips ohne Tier“');
  await pg.click('[data-assign="0c0c0c0c0c0c0c"][data-p="0"]'); await pg.waitForTimeout(900);
  let s = await board();
  check(s.chips.some(c => c.chip === '0c0c0c0c0c0c0c' && c.pet === 0) && /Milow\s*(Chip …\w+\s*Entfernen\s*)*Chip …0C0C0C/.test(await pg.textContent('main')), 'Chip Milow zugeordnet');
  await pg.click('[data-chipdel="0c0c0c0c0c0c0c"]'); await pg.waitForTimeout(900);
  s = await board();
  check(!s.chips.some(c => c.chip === '0c0c0c0c0c0c0c') && await pg.isVisible('[data-assign="0c0c0c0c0c0c0c"][data-p="1"]'), 'Chip wieder entfernt: steht wieder unter „Chips ohne Tier“');
  await tab('tier'); await pg.click('[data-tierpet="1"]'); await pg.waitForTimeout(500);
  check(/frisst an: Napf 1, Napf 2/.test(await pg.textContent('[data-petcard="1"]')), 'Aayla: „frisst an: Napf 1, Napf 2“');
  await edit();
  check(await pg.$$eval('[data-foodcard]', l => l.length) === 2, 'Aayla bearbeiten: Futter beider Näpfe');
  // Kalorien aus: die Seite „Alle“ bleibt, ohne kcal und Urteil
  await post('/api/settings', { kcal_on: false });
  await pg.evaluate(() => load()); await pg.waitForTimeout(600);
  await tab('home'); await pg.click('[data-home="alle"]'); await pg.waitForTimeout(400);
  const off = await pg.textContent('main');
  check(!/kcal|empfohlen/.test(off) && /Wer frisst mehr/.test(off), 'Kalorien aus: „Alle“ ohne kcal und Urteil');
  await post('/api/settings', { kcal_on: true });
  await ctx.close();
}

// 3) Kontrast und Tippflächen auf allen Seiten inkl. „Alle“: Katzen-, Hunde- und gemischter Look, hell und dunkel
for (const [lk, sp0, sp1] of [['cat', 'cat', 'cat'], ['dog', 'dog', 'dog'], ['mix', 'cat', 'dog']]) {
  await post('/api/cat?pet=0', { species: sp0 }); await post('/api/cat?pet=1', { species: sp1 });
  for (const scheme of ['light', 'dark']) {
    const ctx = await b.newContext({ viewport: { width: lk === 'mix' && scheme === 'light' ? 320 : 360, height: 760 }, colorScheme: scheme });
    const pg = await ctx.newPage();
    pg.on('pageerror', e => errors.push(String(e)));
    await pg.goto(base + '/'); await pg.waitForTimeout(900);
    check(await pg.getAttribute('html', 'data-look') === lk, `Board ${lk} ${scheme}: Look „${lk}“`);
    for (const t of ['home', 'alle', 'timeline', 'insights', 'tier', 'feeder', 'settings']) {
      if (t === 'settings') await pg.click('#gear');
      else if (t === 'alle') await pg.click('[data-home="alle"]');
      else await pg.click(`nav button[data-tab="${t}"]`);
      await pg.waitForTimeout(t === 'tier' || t === 'settings' ? 700 : 300);
      await audit(pg, `Board ${lk} ${scheme} ${t}`);
    }
    await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(600);
    await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(400);
    await audit(pg, `Board ${lk} ${scheme} Tier bearbeiten`);
    await pg.click('[data-food="0"] >> nth=0'); await pg.waitForTimeout(300);
    await audit(pg, `Board ${lk} ${scheme} Futter-Auswahl`);
    await ctx.close();
  }
}

// 4) Demo-Haushalte ohne Board: Aayla allein, Milow + Aayla (Auswahl, Seite „Alle“, Futterverlauf)
await fetch(base + '/__down');
for (const mode of ['', 'hund', 'mix']) for (const scheme of ['light', 'dark']) {
  const ctx = await b.newContext({ viewport: { width: 360, height: 760 }, colorScheme: scheme });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/index.html?demo' + (mode ? '=' + mode : '')); await pg.waitForTimeout(800);
  const want = { '': 'cat', hund: 'dog', mix: 'mix' }[mode];
  check(await pg.getAttribute('html', 'data-look') === want, `Demo ${mode || 'katze'} ${scheme}: Look „${want}“`);
  for (const t of ['home', 'alle', 'timeline', 'insights', 'tier', 'feeder', 'settings']) {
    if (t === 'alle') {
      await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(200);
      if (!(await pg.isVisible('[data-home="alle"]'))) { check(mode !== 'mix', `Demo ${mode || 'katze'}: „Alle Tiere“ nur mit zwei Tieren`); continue; }
      await pg.click('[data-home="alle"]');
    } else if (t === 'settings') await pg.click('#gear');
    else await pg.click(`nav button[data-tab="${t}"]`);
    await pg.waitForTimeout(300);
    await audit(pg, `Demo ${mode || 'katze'} ${scheme} ${t}`);
    if (t === 'settings') { await pg.click('[data-act="back"]'); await pg.waitForTimeout(200); }
  }
  if (mode === 'mix' && scheme === 'light') {
    await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(400);
    await pg.click('[data-tierpet="0"]'); await pg.waitForTimeout(300);
    await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300);
    check(await pg.$$eval('[data-foodcard="0"] [data-fdel^="0:"]', l => l.length) === 2 && /Trockenfutter Huhn/.test(await pg.textContent('main')), 'Demo mix: Futterverlauf links mit einem Wechsel');
    await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(200);
    await pg.click('[data-home="napf"]'); await pg.waitForTimeout(200);
    check(await pg.$$eval('.devsel button', l => l.length) === 2, 'zwei Näpfe: Auswahl oben');
    await pg.click('.devsel button[data-dev="1"]'); await pg.waitForTimeout(500);
    check(/Aayla/.test(await pg.textContent('.pet-name')) && await pg.getAttribute('.devsel button[data-dev="1"]', 'aria-selected') === 'true', 'Napf 2 gewählt: Aayla wird gezeigt');
    await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(300);
    await pg.click('[data-tierpet="1"]'); await pg.waitForTimeout(300);
    await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300);
    check(await pg.getAttribute('[data-species="dog"][data-p="1"]', 'class') === 'on', 'Aayla ist ein Hund');
    await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(200);
    await pg.click('[data-home="alle"]'); await pg.waitForTimeout(300);
    const t = await pg.textContent('main');
    check(/im empfohlenen Bereich|frisst (mehr|weniger) als empfohlen/.test(t), 'Demo mix: „Alle“ mit Urteil');
  }
  await ctx.close();
}
await fetch(base + '/__up');
check(!errors.length, 'Seitenfehler: ' + (errors.length ? errors.slice(0, 3).join(' | ') : 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
