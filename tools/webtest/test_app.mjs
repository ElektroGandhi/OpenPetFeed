// Web-App-Test gegen den Board-Mock: Layout (320 und 390 px, hell/dunkel), Tippflächen, Kontraste,
// Schalter, Zielgewicht, Verhalten ohne Verbindung. (Screenshots für die Doku: screenshots.mjs)
//   node test_app.mjs <mock-url> <chrome-headless-shell>
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };
const b = await chromium.launch({ executablePath: chrome });
const TABS = ['home', 'timeline', 'insights', 'tier', 'feeder', 'settings'];   // settings: the gear at the top right

// in the page: smallest text contrast and too small touch targets
const AUDIT = () => {
  const rgb = c => (c.match(/[\d.]+/g) || []).map(Number);
  const lum = ([r, g, b]) => [r, g, b].map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; })
    .reduce((a, v, i) => a + v * [0.2126, 0.7152, 0.0722][i], 0);
  const bgOf = el => { for (; el; el = el.parentElement) { const c = rgb(getComputedStyle(el).backgroundColor); if (c.length === 3 || c[3] > 0.5) return c.slice(0, 3); } return [255, 255, 255]; };
  const low = [], small = [];
  let texts = 0, targets = 0;
  for (const el of document.querySelectorAll('#view *, nav *, .sheet *, #gear')) {
    const r = el.getBoundingClientRect();
    if (!r.width || !r.height || getComputedStyle(el).visibility === 'hidden') continue;
    const own = [...el.childNodes].some(n => n.nodeType === 3 && n.textContent.trim());
    if (el.matches('button, a, input:not([type=file]), label.btn, .chip')) targets++;
    if (own) {
      texts++;
      const fg = rgb(getComputedStyle(el).color), bg = bgOf(el);
      const [a, c] = [lum(fg), lum(bg)].sort((x, y) => y - x), ratio = (a + 0.05) / (c + 0.05);
      const big = parseFloat(getComputedStyle(el).fontSize) >= 24 || (parseFloat(getComputedStyle(el).fontSize) >= 18.66 && +getComputedStyle(el).fontWeight >= 700);
      if (ratio < (big ? 3 : 4.5) && !el.closest('svg')) low.push(`${el.textContent.trim().slice(0, 30)} (${ratio.toFixed(2)})`);
    }
    if (el.matches('button, a, input:not([type=file]), label.btn, .chip') && (r.height < 43.5 || r.width < 43.5)) small.push(`${el.tagName.toLowerCase()} "${(el.textContent || el.getAttribute('aria-label') || '').trim().slice(0, 20)}" ${Math.round(r.width)}x${Math.round(r.height)}`);
  }
  return { low, small, texts, targets, overflow: document.documentElement.scrollWidth - innerWidth };
};

for (const scheme of ['light', 'dark']) for (const width of [320, 390]) {
  const ctx = await b.newContext({ viewport: { width, height: 760 }, deviceScaleFactor: 2, colorScheme: scheme });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/'); await pg.waitForTimeout(700);
  for (const tab of TABS) {
    if (tab === 'settings') await pg.click('#gear'); else await pg.click(`nav button[data-tab="${tab}"]`);
    await pg.waitForTimeout(tab === 'settings' ? 600 : 250);
    const a = await pg.evaluate(AUDIT);
    check(a.overflow <= 0, `${scheme} ${width}px ${tab}: kein seitliches Scrollen (${a.overflow})`);
    check(!a.low.length && a.texts > (tab === 'tier' ? 3 : 10), `${scheme} ${width}px ${tab}: Kontrast >= 4,5:1 bei ${a.texts} Texten ${a.low.length ? a.low.slice(0, 4).join('; ') : ''}`);
    check(!a.small.length && a.targets > 3, `${scheme} ${width}px ${tab}: ${a.targets} Bedienelemente >= 44 px ${a.small.length ? a.small.slice(0, 4).join('; ') : ''}`);
  }
  await ctx.close();
}

// Bedienung: Schalter, Zielgewicht rechts (bis 500 g)
{
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/'); await pg.waitForTimeout(600);
  await pg.click('#gear'); await pg.waitForTimeout(500);   // since 3.0: display settings behind the gear
  await pg.click('[data-toggle="night_on"]'); await pg.waitForTimeout(400);
  const st = await (await fetch(base + '/api/settings')).json();
  check(st.night_on === true && (await pg.getAttribute('[data-toggle="night_on"]', 'aria-checked')) === 'true', 'Schalter Nachtruhe schaltet ein (Board + Anzeige)');
  check(await pg.isVisible('a[href="/mqtt"]') && await pg.isVisible('a[href="/wifi"]'), 'Einstellungen: Links zu WLAN und Home Assistant vorhanden');
  await pg.click('nav button[data-tab="feeder"]'); await pg.waitForTimeout(300);
  await pg.click('[data-bowl="r"]'); await pg.waitForTimeout(150);
  for (let i = 0; i < 3; i++) await pg.click('[data-step="1"]');
  await pg.click('[data-act="target"]'); await pg.waitForTimeout(400);
  const s2 = await (await fetch(base + '/api/state')).json();
  check(s2.target_r === 43, `Zielgewicht rechts gesendet (${s2.target_r} g)`);
  // Board fällt aus: letzte Werte bleiben, Hinweis mit Stand, keine Demo-Daten
  // since 3.10.1: one load without an answer is no reason for the hint yet (weak signal: slow connections are normal)
  await fetch(base + '/__down');
  await pg.evaluate(() => load()); await pg.waitForTimeout(500);
  check(!(await pg.isVisible('.offline')), 'Board kurz weg (ein Fehlversuch): noch kein Hinweis, letzte Werte bleiben');
  await pg.evaluate(async () => { await load(); lastOk = Date.now() - 31000; await load(); }); await pg.waitForTimeout(500);
  check(await pg.isVisible('.offline') && !(await pg.isVisible('#demo')), 'Board weg (3 Fehlversuche, 30 s ohne Antwort): Hinweis „Keine Verbindung“, keine Demo-Daten');
  await fetch(base + '/__up');
  await pg.click('[data-act="retry"]'); await pg.waitForTimeout(600);
  check(!(await pg.isVisible('.offline')), '„Nochmal versuchen“: Hinweis verschwindet, wenn das Board wieder da ist');
  await ctx.close();
}
// Erster Aufruf ohne Board: Hinweis statt erfundener Werte
{
  await fetch(base + '/__down');
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
  const pg = await ctx.newPage();
  await pg.goto(base + '/'); await pg.waitForTimeout(700);
  const txt = await pg.textContent('#view');
  check(txt.includes('Kein Kontakt zum Napf-Hub') && !(await pg.isVisible('#demo')), 'ohne Board: Hinweis-Karte (mit Spruch) statt Demo-Daten');
  await pg.goto(base + '/?demo'); await pg.waitForTimeout(700);
  check(await pg.isVisible('#demo'), 'mit ?demo: Demo-Daten (für Screenshots/Ausprobieren)');
  await ctx.close();
  await fetch(base + '/__up');
}
await b.close();
console.log('Seitenfehler:', errors.length ? errors : 'keine');
process.exit(ok && !errors.length ? 0 : 1);
