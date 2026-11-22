// Web-App-Test gegen den Board-Mock: Name/Foto setzen, zweites Handy, Übernahme alter Browserdaten.
import { createRequire } from 'module';
// playwright-core: 'npm i playwright-core' hier im Ordner, oder OCF_NODE_MODULES=<Ordner mit node_modules>
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome, img, outdir] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const errors = [];
const b = await chromium.launch({ executablePath: chrome });
const phone = async (init) => {
  const ctx = await b.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 2 });
  if (init) await ctx.addInitScript(init);
  const pg = await ctx.newPage();
  pg.on('pageerror', e => errors.push(String(e)));
  await pg.goto(base + '/'); await pg.waitForTimeout(800);
  return { ctx, pg };
};
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

// 1) Handy 1: erster Start zeigt den Tipp; Bild/Name antippen öffnet das Profil; Name und Foto setzen
let { ctx, pg } = await phone();
check(await pg.isVisible('.hint'), 'erster Start: Tipp „Name und Foto eintragen“ sichtbar');
await pg.click('.pet-head .avatar'); await pg.waitForTimeout(200);
check(await pg.isVisible('#nm'), 'Antippen des Bildes öffnet das Profil');
await pg.fill('#nm', '€€€€€€€€€€€€€€€€€€€€'); await pg.click('[data-act="save-name"]'); await pg.waitForTimeout(400);
check((await board()).name === '' && await pg.isVisible('#nm'), 'Name mit mehr als 48 Bytes (20 × €) wird nicht gesendet, Profil bleibt offen');
await pg.fill('#nm', 'Mimi'); await pg.click('[data-act="save-name"]');
await pg.waitForTimeout(400);
await pg.click('.pet-head .avatar'); await pg.waitForTimeout(200);
await pg.setInputFiles('input[data-photo]', img); await pg.waitForTimeout(1500);
let s = await board();
check(s.name === 'Mimi', `Board kennt den Namen (${s.name})`);
check(s.jpg_len > 1000 && s.jpg_len < 104 * 1024, `JPEG auf dem Board (${s.jpg_len} B)`);
check(s.thumb_len === 18432, `Vorschaubild 96x96 RGB565 auf dem Board (${s.thumb_len} B)`);
await ctx.close();

// 2) Handy 2 (leerer Browser, z. B. das Handy der Frau): sieht dieselbe Katze
({ ctx, pg } = await phone());
await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(500);
const name = await pg.textContent('.pet-name');
const src = await pg.getAttribute('.pet-head .avatar img', 'src').catch(() => null);
check(name.trim() === 'Mimi', `zweites Handy zeigt den Namen (${name.trim()})`);
check(src && src.startsWith('/api/photo'), `zweites Handy zeigt das Board-Foto (${src})`);
const loaded = await pg.evaluate(() => { const i = document.querySelector('.pet-head .avatar img'); return i && i.complete && i.naturalWidth; });
check(loaded === 256, `Foto lädt, 256 px breit (${loaded})`);
check(!(await pg.isVisible('.hint')), 'mit Namen auf dem Board kein Tipp mehr');
await pg.screenshot({ path: outdir + '/handy2-start.png' });
// Foto entfernen (Profil -> Foto entfernen): Board ohne Foto, App zeigt den Anfangsbuchstaben
await pg.click('.pet-head .avatar'); await pg.waitForTimeout(200);
await pg.click('[data-act="photo-del"]'); await pg.waitForTimeout(600);
s = await board();
check(s.jpg_len === 0 && s.thumb_len === 0, `Foto entfernt (jpg ${s.jpg_len} B, thumb ${s.thumb_len} B)`);
check((await pg.textContent('.pet-head .avatar')).trim() === 'M', 'App zeigt wieder den Anfangsbuchstaben');
await ctx.close();

// 3) Übernahme: Board leer machen ist im Mock nicht nötig - neuer Mock-Lauf prüft das separat (Parameter)
await b.close();
console.log('Seitenfehler:', errors.length ? errors : 'keine');
process.exit(ok && !errors.length ? 0 : 1);
