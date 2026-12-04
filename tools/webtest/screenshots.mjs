// Screenshots der Web-App für die Doku: Milow mit Bild, 30 Tage Beispieldaten (eingebauter Demo-Modus), hell/dunkel.
//   node tools/webtest/screenshots.mjs <chrome-headless-shell> <ziel-ordner>
import { createRequire } from 'module';
import fs from 'fs';
import path from 'path';
import { fileURLToPath } from 'url';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , chrome, outdir] = process.argv;
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const photo = 'data:image/png;base64,' + fs.readFileSync(path.join(root, 'docs/bilder/milow.png')).toString('base64');
const url = 'file://' + path.join(root, 'web/index.html') + '?demo';
const b = await chromium.launch({ executablePath: chrome });
for (const scheme of ['light', 'dark']) {
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 2, colorScheme: scheme });
  await ctx.addInitScript(([p]) => { localStorage.setItem('ocf.name', JSON.stringify('Milow')); localStorage.setItem('ocf.photo', JSON.stringify(p)); }, [photo]);
  await ctx.clock.install({ time: new Date('2026-11-22T19:40:00') });   // ein Abend mit einem vollen Futter-Tag
  const pg = await ctx.newPage();
  await pg.goto(url); await pg.waitForTimeout(600);
  await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
  for (const tab of ['home', 'timeline', 'insights', 'tier', 'feeder', 'settings']) {   // since 3.0: Tier, settings behind the gear
    if (tab === 'settings') await pg.click('#gear'); else await pg.click(`nav button[data-tab="${tab}"]`);
    await pg.waitForTimeout(400);
    await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
    await pg.screenshot({ path: `${outdir}/${scheme}-${tab}.png` });
    if (tab === 'tier') {   // the health part further down: nutrition (FEDIAF), litter box, medication, diary
      await pg.evaluate(() => { const n = document.querySelector('[data-nutri]'); if (n) { n.open = true; n.scrollIntoView({ block: 'start' }); } window.scrollBy(0, -60); });
      await pg.screenshot({ path: `${outdir}/${scheme}-gesundheit.png` });
      await pg.evaluate(() => window.scrollTo(0, 0));
      await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300);   // since 3.3: all settings of the animal
      await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
      await pg.screenshot({ path: `${outdir}/${scheme}-tier-bearbeiten.png` });
      await pg.click('.edithead [data-act="tier-edit"]'); await pg.waitForTimeout(200);
    }
    if (tab === 'settings') { await pg.click('[data-act="back"]'); await pg.waitForTimeout(200); }
  }
  await pg.click('nav button[data-tab="home"]'); await pg.click('[data-act="profile"] >> nth=0'); await pg.waitForTimeout(250);
  await pg.screenshot({ path: `${outdir}/${scheme}-profil.png` });
  await ctx.close();
}
// since 1.4.0: a dog household, cat + dog (neutral look with feeder selection), the food sheet. Served over
// http; without a board the app shows its demo households.
const http = await import('http');
const srv = http.createServer((q, r) => {
  const f = path.join(root, 'web', decodeURIComponent(q.url.split('?')[0]).replace(/^\/+/, '') || 'index.html');
  if (!f.startsWith(path.join(root, 'web')) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) { r.writeHead(404); return r.end(); }
  r.writeHead(200, { 'Content-Type': f.endsWith('.json') ? 'application/json' : 'text/html; charset=utf-8' }); r.end(fs.readFileSync(f));
}).listen(0, '127.0.0.1');
await new Promise(res => srv.once('listening', res));
const web = `http://127.0.0.1:${srv.address().port}/index.html?demo`;
for (const [mode, file] of [['hund', 'hund-home'], ['mix', 'mix-home']]) {
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 2, colorScheme: 'light' });
  if (mode === 'mix') await ctx.addInitScript(([p]) => { localStorage.setItem('ocf.photo', JSON.stringify(p)); }, [photo]);
  await ctx.clock.install({ time: new Date('2026-11-22T19:40:00') });
  const pg = await ctx.newPage();
  await pg.goto(web + '=' + mode); await pg.waitForTimeout(900);
  await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
  await pg.screenshot({ path: `${outdir}/${file}.png` });
  if (mode === 'mix') {
    // since 1.5.0: the shared page of all animals, the food history of a feeder (one change five days ago)
    await pg.click('[data-home="alle"]'); await pg.waitForTimeout(300);
    await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
    await pg.screenshot({ path: `${outdir}/mix-alle.png` });
    await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(300);
    await pg.click('[data-tierpet="0"]'); await pg.waitForTimeout(300);
    await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(300);   // since 3.3 the food lists sit on the edit page
    await pg.evaluate(() => { document.getElementById('demo').hidden = true; document.getElementById('futter').scrollIntoView({ block: 'start' }); window.scrollBy(0, -10); });
    await pg.screenshot({ path: `${outdir}/mix-futterverlauf.png` });
    await pg.click('[data-food="0"] >> nth=0'); await pg.waitForTimeout(300);
    await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
    await pg.screenshot({ path: `${outdir}/light-futter.png` });
  }
  await ctx.close();
}
srv.close();
await b.close();
console.log('Screenshots in', outdir);
