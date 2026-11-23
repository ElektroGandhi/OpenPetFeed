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
  for (const tab of ['home', 'timeline', 'insights', 'feeder']) {
    await pg.click(`nav button[data-tab="${tab}"]`); await pg.waitForTimeout(250);
    await pg.evaluate(() => { document.getElementById('demo').hidden = true; });
    await pg.screenshot({ path: `${outdir}/${scheme}-${tab}.png` });
  }
  await pg.click('nav button[data-tab="home"]'); await pg.click('[data-act="profile"] >> nth=0'); await pg.waitForTimeout(250);
  await pg.screenshot({ path: `${outdir}/${scheme}-profil.png` });
  await ctx.close();
}
await b.close();
console.log('Screenshots in', outdir);
