// Web-App-Test für die Funktionen aus der Übergabe vom 23.11.2026: SD-Speicher, Firmware-Update über WLAN,
// eine große Schale, Chipnummern. Läuft gegen den Board-Mock mit OCF_MOCK_CHIPS=1.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };
const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 }, deviceScaleFactor: 2 });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
await pg.goto(base + '/'); await pg.waitForTimeout(800);
const feeder = async () => { await pg.click('nav button[data-tab="feeder"]'); await pg.waitForTimeout(600); };
// since 3.0 storage, firmware and chips are on the settings page (gear at the top right)
const settings = async () => { if ((await pg.getAttribute('#gear', 'aria-pressed')) !== 'true') await pg.click('#gear'); await pg.waitForTimeout(700); };
const text = async () => pg.textContent('main').catch(() => pg.textContent('body'));

// 1) Speicher: SD-Karte und interner Speicher werden angezeigt, Archiv-Schalter geht ans Board
await settings();
let t = await text();
check(/SD-Karte/.test(t) && /eingelegt · 7,3 GB frei/.test(t), 'Speicher: SD-Karte eingelegt, 7,3 GB frei');
check(/Interner Speicher/.test(t) && /0 % belegt/.test(t), 'Speicher: interner Speicher in Prozent (120 von 32.640 → 0 %)');
await pg.click('[data-toggle="sd_archive"]'); await pg.waitForTimeout(800);
check((await board()).settings.sd_archive === true, 'Schalter „Verlauf auf SD-Karte sichern“ schaltet am Board ein');
check(await pg.getAttribute('[data-toggle="sd_archive"]', 'aria-checked') === 'true', 'Schalter zeigt „ein“');

// 2) Chipnummern (seit 1.5.0 gehören sie einem Tier): Tier anlegen, dann listet die App beide Chips aus dem Verlauf;
//    der eigene wird Milow zugeordnet, der andere bleibt fremd
await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(400);
await pg.click('[data-act="pet-new"]'); await pg.waitForTimeout(200);
await pg.fill('#nm', 'Milow'); await pg.click('[data-act="save-name"]'); await pg.waitForTimeout(900);
await settings();
t = await text();
check(/Chips ohne Tier/.test(t) && /Chip …05E8C1/.test(t) && /Chip …0E9F21/.test(t), 'Chips aus dem Verlauf werden gelistet (…05E8C1, …0E9F21)');
await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(300);
check(/noch keinem Tier gehört/.test(await text()), 'Startseite: Tipp, den Chip zuzuordnen (vorher zählt jeder Besuch als fremd)');
await pg.click('.hint[data-act="chips"]'); await pg.waitForTimeout(600);
await pg.click('[data-assign="0102030405e8c1"][data-p="0"]'); await pg.waitForTimeout(900);
let s = await board();
check(s.chips.length === 1 && s.chips[0].pet === 0 && s.chips[0].name === 'Milow', `Chip am Board Milow zugeordnet (${JSON.stringify(s.chips)})`);
check(/Milow\s*Chip …05E8C1/.test(await text()) && !(await pg.$('[data-assign="0102030405e8c1"]')),
      'Chip steht jetzt bei Milow, nicht mehr unter „Chips ohne Tier“');
await pg.click('nav button[data-tab="timeline"]'); await pg.waitForTimeout(300);
t = await text();
check(/Fremde Katze/.test(t) && /Milow hat gefuttert/.test(t), 'Verlauf: Milow mit seinem Chip, der andere Chip ist „Fremde Katze“');
await feeder();

// 3) Eine große Schale: umstellen sendet /api/bowls, die Anzeige hat nur noch eine Schale
await pg.click('[data-bowls="1"]'); await pg.waitForTimeout(600);
check((await board()).bowls === 1, 'Umstellen auf eine große Schale geht ans Board');
await pg.click('nav button[data-tab="home"]'); await pg.waitForTimeout(500);
check(await pg.$('.bowls.single') !== null, 'Start-Seite zeigt eine einzige Schale');
await feeder();
await pg.click('[data-bowls="2"]'); await pg.waitForTimeout(600);
check((await board()).bowls === 2, 'zurück auf zwei Schalen');

// 4) Firmware-Update: Datei wählen → Upload → App erkennt den neuen Build
await settings();
check(await pg.$('input[data-fw]') !== null, 'Firmware: Dateiauswahl sichtbar, solange Updates erlaubt sind');
const bin = Buffer.alloc(4096, 0); bin[0] = 0xE9;   // ESP image magic
await pg.setInputFiles('input[data-fw]', { name: 'opencatfeed.bin', mimeType: 'application/octet-stream', buffer: bin });
await pg.waitForFunction(() => /Firmware|Update/.test((document.querySelector('.toast') || {}).textContent || ''), null, { timeout: 15000 }).catch(() => null);
const toastText = await pg.textContent('.toast').catch(() => '');
check((await board()).build === 'b2' && /Neue Firmware läuft: Version 1\.2\.1/.test(toastText), `Update hochgeladen, neue Version erkannt („${toastText}“)`);
await pg.waitForTimeout(800);
await pg.click('[data-toggle="ota_allowed"]'); await pg.waitForTimeout(800);
check((await board()).settings.ota_allowed === false, 'Updates über WLAN lassen sich ausschalten');
check(await pg.$('input[data-fw]') === null, 'ausgeschaltet: keine Dateiauswahl mehr');

await b.close();
console.log('Seitenfehler:', errors.length ? errors : 'keine');
process.exit(ok && !errors.length ? 0 : 1);
