// Web-App-Test für 3.13 / FW 1.14.0: Ausreißer beim Gewicht. Ein Klo-Wert weit weg von den Vortagen ist „auffällig“
// und zählt nicht (hohler Ring, nicht in Linie und Trend); Antippen öffnet ein Blatt mit Verwerfen / Trotzdem zählen /
// Wieder zählen (POST /api/weight/mark); der Schalter unter Bearbeiten setzt die Prüfung (POST /api/weight/check).
// Kontrast und Tippflächen von Blatt und Ringen hell und dunkel. Läuft gegen den Board-Mock.
//   node test_ausreisser.mjs <base> <chrome>
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const litter = async () => (await fetch(base + '/api/litter?pet=0')).json();
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// Milow 4,8 kg; 10 Tage Klo-Gewicht um 4,8 kg, vor 3 Tagen 5,4 kg (Katzenklo schief: 12 % über dem Median)
await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat', weight_g: 4800 });
const now = Math.floor(Date.now() / 1000), ws = { 10: 4800, 9: 4820, 8: 4790, 7: 4810, 6: 4800, 5: 4830, 4: 4805, 3: 5400, 2: 4815, 1: 4800 };
for (let d = 10; d >= 1; d--) await post('/api/litter', { pet: 0, t: now - d * 86400 - 60, secs: 90, weight_g: ws[d] });
let L = await litter();
const sus = (L.days || []).find(x => x.weight_g === 5400) || {}, D = sus.day;
check(L.check === true && sus.flag === 'sus' && sus.counts === false, `Mock: 5,4 kg auffällig, zählt nicht (check ${L.check}, flag ${sus.flag}, counts ${sus.counts})`);
check((L.days || []).filter(x => x.counts).length === 9, 'Mock: die anderen 9 Tage zählen');

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
const sent = [];
pg.on('request', r => { if (r.method() === 'POST' && r.url().includes('/api/weight/')) sent.push([new URL(r.url()).pathname, JSON.parse(r.postData() || '{}')]); });
const hist = async () => (await pg.$('[data-history]')) ? pg.textContent('[data-history]') : '';
const pt = () => pg.$(`[data-history] [data-wday="${D}"]`);
// force: the whole chart takes the tap, grid lines may lie on top of a point
const openPt = async () => { if (!(await pt())) return ''; await pg.click(`[data-history] [data-wday="${D}"]`, { force: true }); await pg.waitForTimeout(300); return (await pg.$('.sheet')) ? pg.textContent('.sheet') : ''; };
const mark = async (m, label) => {
  const n = sent.length, btn = await pg.$(`.sheet [data-wmark="${m}"]`);
  check(!!btn && (await btn.textContent()).includes(label), `Blatt: Knopf „${label}“`);
  if (!btn) return;
  await btn.click(); await pg.waitForTimeout(1200);
  const s = sent[n] || [];
  check(s[0] === '/api/weight/mark' && s[1].pet === 0 && s[1].day === D && s[1].mark === m, `„${label}“ sendet mark ${m} (${JSON.stringify(s[1] || null)})`);
};
await pg.goto(base + '/'); await pg.waitForTimeout(900);
await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(1500);

let tx = await hist();
let g = await pt();
check(!!g && (await g.getAttribute('data-flag')) === 'sus' && (await g.getAttribute('data-counts')) === '0', 'auffälliger Tag als eigener Punkt, zählt nicht');
check(!!(await pg.$(`[data-history] [data-wday="${D}"] circle[fill="none"]`)), 'auffälliger Punkt als hohler Ring');
const poly = await pg.$eval('[data-history] svg polyline', e => e.getAttribute('points').trim().split(/\s+/).length).catch(() => 0);
check(poly === 9, `Linie nur aus den 9 zählenden Werten (${poly})`);
check(/Gewicht stabil/.test(tx), 'Trend ohne den Ausreißer: Gewicht stabil');
check(/zählt nicht/.test(tx) && /antippen/.test(tx), 'Hinweis unter der Kurve: zählt nicht – antippen');

// contrast of the rings and the sheet, light and dark; touch targets of the sheet
const AUDIT = () => {
  const rgb = c => (c.match(/[\d.]+/g) || []).map(Number);
  const lum = ([r, g, b]) => [r, g, b].map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }).reduce((a, v, i) => a + v * [0.2126, 0.7152, 0.0722][i], 0);
  const ratio = (f, b) => { const [a, c] = [lum(f), lum(b)].sort((x, y) => y - x); return (a + 0.05) / (c + 0.05); };
  if (!document.querySelector('.sheet')) return { rings: [], low: ['kein Blatt'], small: [] };
  const card = rgb(getComputedStyle(document.querySelector('[data-history]')).backgroundColor);
  const rings = [...document.querySelectorAll('[data-history] [data-counts="0"] circle[fill="none"]')].map(c => ratio(rgb(getComputedStyle(c).stroke), card));
  const sh = document.querySelector('.sheet'), sbg = rgb(getComputedStyle(sh).backgroundColor), low = [], small = [];
  for (const el of sh.querySelectorAll('*')) {
    const r = el.getBoundingClientRect();
    if (!r.width) continue;
    if ([...el.childNodes].some(n => n.nodeType === 3 && n.textContent.trim())) {
      let bg = sbg; for (let e = el; e && e !== sh; e = e.parentElement) { const c = rgb(getComputedStyle(e).backgroundColor); if (c.length === 3 || c[3] > .5) { bg = c.slice(0, 3); break; } }
      const q = ratio(rgb(getComputedStyle(el).color), bg); if (q < 4.5) low.push(el.textContent.trim().slice(0, 20) + ' ' + q.toFixed(2));
    }
    if (el.matches('button') && (r.height < 43.5 || r.width < 43.5)) small.push(el.textContent.trim().slice(0, 20));
  }
  return { rings, low, small };
};
for (const th of ['light', 'dark']) {
  await pg.evaluate(th => { store.set('theme', th); applyTheme(); render(); }, th); await pg.waitForTimeout(200);
  await openPt();
  const a = await pg.evaluate(AUDIT);
  check(a.rings.length && a.rings.every(r => r >= 3), `${th}: Ring hebt sich ab (≥ 3:1: ${a.rings.map(r => r.toFixed(2)).join(', ')})`);
  check(!a.low.length, `${th}: Blatt-Text ≥ 4,5:1 (${a.low.join(' | ') || 'ok'})`);
  check(!a.small.length, `${th}: Knöpfe im Blatt ≥ 44 px (${a.small.join(' | ') || 'ok'})`);
  await pg.evaluate(() => closeSheet());
}
await pg.evaluate(() => { store.set('theme', 'auto'); applyTheme(); render(); });

let st = await openPt();
check(st.includes('5,4 kg') && /auffällig/.test(st) && /12,\d % über dem Wert der Vortage/.test(st) && /Katzenklo/.test(st), 'Blatt: Datum, Wert, Quelle, auffällig mit % (' + st.replace(/\s+/g, ' ').slice(0, 140) + ')');
check(!!(await pg.$('.sheet [data-wmark="ok"]')), 'Blatt (auffällig): „Trotzdem zählen“ da');
const navs = await pg.$$('.sheet [data-wnav]');
if (navs.length) { await navs[0].click(); await pg.waitForTimeout(200); }
st = await pg.textContent('.sheet');
check(navs.length === 2 && /4,8\d* kg/.test(st) && !st.includes('5,4 kg'), 'Blatt: Tag davor per Knopf (große Tippfläche statt kleiner Punkte)');
await pg.evaluate(() => closeSheet()); await openPt();
await mark('off', 'Wert verwerfen');
check(/Gespeichert/.test(await pg.textContent('.toast').catch(() => '')), 'Toast „Gespeichert“');
L = await litter();
check((L.days.find(x => x.day === D) || {}).flag === 'off', 'Mock: Tag verworfen');
g = await pt();
check(!!g && (await g.getAttribute('data-flag')) === 'off', 'App: Punkt als verworfen gezeichnet');
st = await openPt();
check(/verworfen/.test(st), 'Blatt: Status verworfen');
check(!!(await pg.$('.sheet [data-wmark="ok"]')), 'Blatt (verworfen, aber auffällig): „Trotzdem zählen“ da – „Wieder zählen“ allein ließe ihn nicht zählen');
await mark('auto', 'Wieder automatisch prüfen');
check((await litter()).days.find(x => x.day === D).flag === 'sus', 'Mock: wieder automatisch (auffällig)');

await openPt();
await mark('ok', 'Trotzdem zählen');
check((await litter()).days.find(x => x.day === D).counts === true, 'Mock: bestätigt, zählt');
tx = await hist();
check(!/Gewicht stabil/.test(tx) && (await pg.$eval('[data-history] svg polyline', e => e.getAttribute('points').trim().split(/\s+/).length)) === 10, 'App: bestätigter Wert in Linie und Trend');
st = await openPt();
check(/bestätigt/.test(st) && !!(await pg.$('.sheet [data-wmark="off"]')), 'Blatt (bestätigt): Status und „Wert verwerfen“');
await mark('auto', 'Wieder automatisch prüfen');

// switch under "Bearbeiten": automatic check off and on again
await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(600);
let sw = await pg.$('[data-act="wcheck"]');
check(!!sw && (await sw.getAttribute('aria-checked')) === 'true', 'Bearbeiten: Schalter „Ausreißer … aussortieren“ an');
check(/mehr als 5 %/.test(await pg.textContent('main')), 'Schalter mit Erklärung (5 %)');
let n = sent.length;
if (sw) { await sw.click(); await pg.waitForTimeout(1200); }
else { await b.close(); process.exit(1); }
check(sent[n] && sent[n][0] === '/api/weight/check' && sent[n][1].on === false, 'Schalter sendet check aus');
check((await litter()).check === false && (await pg.getAttribute('[data-act="wcheck"]', 'aria-checked')) === 'false', 'Prüfung aus (Mock und Schalter)');
await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(800);
g = await pt();
check(!!g && (await g.getAttribute('data-counts')) === '1', 'Prüfung aus: auffälliger Wert zählt');
st = await openPt();
check(/Prüfung ist aus/.test(st), 'Blatt: zählt, weil die Prüfung aus ist');
await pg.evaluate(() => closeSheet());
await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(600);
n = sent.length;
await pg.click('[data-act="wcheck"]'); await pg.waitForTimeout(1200);
check(sent[n] && sent[n][1].on === true && (await litter()).check === true, 'Schalter wieder an');

// English
await post('/api/settings', { lang: 'en' });
await pg.goto(base + '/'); await pg.waitForTimeout(1200);
await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(1500);
st = await openPt();
check(/Discard value|Count anyway/.test(st) && !/Wert|zählen|auffällig|Katzenklo/.test(st), 'Englisch: Blatt ohne deutsche Wörter (' + st.replace(/\s+/g, ' ').slice(0, 100) + ')');
await post('/api/settings', { lang: 'de' });

check(!errors.length, 'Seitenfehler: ' + (errors.join(' | ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
