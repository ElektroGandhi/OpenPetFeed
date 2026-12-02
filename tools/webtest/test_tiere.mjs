// Web-App-Test für 1.4.0: Tier je Napf (Katze/Hund), Futter aus der Datenbank oder von der Packung, Kalorien,
// Tagesziel, Aussehen Katze/Hund/gemischt (Kontrast, Tippflächen), Napf-Auswahl. Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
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

// 1) Katze am echten (Mock-)Board: Futter wählen, eigenes Futter, Gewicht, Faktor, Ziel
{
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/'); await pg.waitForTimeout(900);
  await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(200);
  check(await pg.isVisible('[data-act="food-setup"]'), 'ohne Futter: Startseite bittet um „Futter eintragen“');
  await pg.click('[data-act="food-setup"]'); await pg.waitForTimeout(400);
  check(await pg.isVisible('[data-food="0"]') && await pg.isVisible('[data-species="dog"]'), 'Napf-Seite: Tier (Katze/Hund) und Futter je Schale');
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  const n0 = await pg.$$eval('#fl [data-pick]', l => l.length);
  await pg.fill('#fq', 'royal'); await pg.waitForTimeout(200);
  const hits = await pg.$$eval('#fl [data-pick]', l => l.map(x => x.textContent));
  check(n0 > 3 && hits.length && hits.every(h => /royal/i.test(h)), `Datenbank: ${n0} Katzen-Trockenfutter, Suche „royal“ findet ${hits.length}`);
  await pg.fill('#fq', ''); await pg.waitForTimeout(150);
  await pg.click('#fl [data-pick]'); await pg.waitForTimeout(600);
  let s = await board();
  check(s.food[0].length === 1 && s.food[0][0].kcal >= 280 && s.food[0][0].kcal <= 480, `Futter links am Board: ${JSON.stringify(s.food[0][0])}`);
  await pg.click('[data-food="1"]'); await pg.waitForTimeout(300);
  await pg.click('details summary'); await pg.waitForTimeout(100);
  await pg.fill('#fn', 'Nassfutter Huhn');
  for (const [id, v] of [['pp', '11'], ['pf', '5'], ['pi', '0,5'], ['pa', '2'], ['pw', '80']]) await pg.fill('#' + id, v);
  await pg.waitForTimeout(100);
  check(await pg.inputValue('#fk') === '86' && /86 kcal/.test(await pg.textContent('#fcalc')),
        'eigenes Futter: aus 11 % Protein, 5 % Fett, 0,5 % Faser, 2 % Asche, 80 % Feuchte -> 86 kcal/100 g (FEDIAF)');
  await pg.click('[data-act="food-own"]'); await pg.waitForTimeout(600);
  s = await board();
  check(s.food[1].length === 1 && s.food[1][0].kcal === 86 && s.food[1][0].name === 'Nassfutter Huhn', 'eigenes Futter rechts am Board gespeichert');
  await pg.fill('[data-pet="weight"]', '4,5'); await pg.press('[data-pet="weight"]', 'Tab'); await pg.waitForTimeout(500);
  await pg.selectOption('[data-pet="factor"]', '120'); await pg.waitForTimeout(600);
  s = await board();
  check(s.weight_g === 4500 && s.factor_pct === 120 && s.goal === 260, `Gewicht 4,5 kg, kastriert (× 1,2) -> Ziel ${s.goal} kcal (70 × 4,5^0,75 × 1,2 = 260)`);
  check(/260 kcal/.test(await pg.textContent('main')), 'Napf-Seite zeigt das berechnete Ziel');
  await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(300);
  const home = await pg.textContent('main');
  // Mock-Verlauf: Mahlzeiten von heute mit 4 g links + 1 g rechts
  check(/kcal/.test(home) && /von 260 kcal/.test(home), 'Startseite: Kalorien heute und Tagesziel');
  await pg.click('nav button[data-tab="timeline"]'); await pg.waitForTimeout(300);
  check(/· \d+ kcal/.test(await pg.textContent('main')), 'Verlauf: kcal je Mahlzeit');
  // Hund: Aussehen und Wörter wechseln
  await pg.click('nav button[data-tab="feeder"]'); await pg.waitForTimeout(300);
  await pg.click('[data-species="dog"]'); await pg.waitForTimeout(900);
  s = await board();
  check(s.species === 'dog' && await pg.getAttribute('html', 'data-look') === 'dog' && (await pg.title()) === 'OpenDogFeed', 'Hund gewählt: Board, Hunde-Look, Titel');
  await pg.click('[data-food="0"]'); await pg.waitForTimeout(300);
  check(/Hundefutter wird angezeigt/.test(await pg.textContent('.sheet')), 'Futtersuche zeigt jetzt Hundefutter');
  await pg.click('.sheet [data-act="close"]'); await pg.waitForTimeout(150);
  await pg.click('[data-act="pair"]'); await pg.waitForTimeout(500);
  check((await board()).log.includes('pair') && /Koppeln läuft/.test(await pg.textContent('main')), 'weiteren Napf koppeln: Board öffnet das Koppeln');
  await pg.click('[data-species="cat"]'); await pg.waitForTimeout(700);
  await ctx.close();
}

// 2) Aussehen: Kontrast und Tippflächen in Hunde- und Misch-Look, hell und dunkel; Napf-Auswahl
await fetch(base + '/__down');   // board off: ?demo=... shows the demo households (one dog / cat + dog)
for (const mode of ['hund', 'mix']) for (const scheme of ['light', 'dark']) {
  const ctx = await b.newContext({ viewport: { width: 360, height: 760 }, colorScheme: scheme });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/index.html?demo=' + mode); await pg.waitForTimeout(800);
  const want = mode === 'hund' ? 'dog' : 'mix';
  check(await pg.getAttribute('html', 'data-look') === want, `${mode} ${scheme}: Look „${want}“`);
  for (const tab of ['home', 'timeline', 'insights', 'feeder']) {
    await pg.click(`nav button[data-tab="${tab}"]`); await pg.waitForTimeout(250);
    const a = await pg.evaluate(AUDIT);
    check(!a.low.length && !a.small.length && a.overflow <= 0 && a.texts > 10,
          `${mode} ${scheme} ${tab}: Kontrast >= 4,5:1 bei ${a.texts} Texten, Tippflächen >= 44 px${a.low.length ? ' ' + a.low.slice(0, 3).join('; ') : ''}${a.small.length ? ' ' + a.small.slice(0, 3).join('; ') : ''}`);
  }
  if (mode === 'mix' && scheme === 'light') {
    await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(200);
    check(await pg.$$eval('.devsel button', l => l.length) === 2, 'zwei Näpfe: Auswahl oben mit zwei Tieren');
    await pg.click('.devsel button[data-dev="1"]'); await pg.waitForTimeout(500);
    const t = await pg.textContent('main');
    check(/Bello/.test(t) && await pg.getAttribute('.devsel button[data-dev="1"]', 'aria-selected') === 'true', 'Napf 2 gewählt: Bello wird gezeigt');
    await pg.click('[data-food="0"]').catch(() => {});
    await pg.click('nav button[data-tab="feeder"]'); await pg.waitForTimeout(300);
    check(await pg.getAttribute('[data-species="dog"]', 'class') === 'on', 'Napf 2 ist ein Hund');
  }
  await ctx.close();
}
await fetch(base + '/__up');
check(!errors.length, 'Seitenfehler: ' + (errors.length ? errors.slice(0, 3).join(' | ') : 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
