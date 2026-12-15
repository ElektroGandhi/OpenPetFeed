// Web-App-Test für 3.7.0 (Board 1.12.0, API v1): /api/info, Zugangsschutz für Änderungen, Schlüssel auf einem
// zweiten Handy eingeben, Chip anlernen aus der App, WLAN neu einrichten (zweimal tippen). Läuft gegen den Board-Mock.
import { createRequire } from 'module';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const post = (path, body, h = {}) => fetch(base + path, { method: 'POST', headers: h, body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };

await post('/api/cat', { pet: -1, name: 'Milow', species: 'cat' });
const info = await (await fetch(base + '/api/info')).json();
check(info.api === 1 && info.variant === 'milow' && info.token_on === false, `/api/info: API 1, Variante milow, Schutz aus (${JSON.stringify(info)})`);

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
await pg.goto(base + '/'); await pg.waitForTimeout(900);
await pg.click('#gear'); await pg.waitForTimeout(900);
check(await pg.getAttribute('[data-act="token-toggle"]', 'aria-checked') === 'false', 'Einstellungen: Zugangsschutz ab Werk aus');
await pg.click('[data-act="token-toggle"]'); await pg.waitForTimeout(800);
const tok = await pg.inputValue('#tokshow');
check(/^[A-Za-z0-9]{32}$/.test(tok) && (await (await fetch(base + '/api/info')).json()).token_on, `Schutz an: 32 Zeichen Schlüssel angezeigt (${tok.slice(0, 4)}…)`);
const r1 = await post('/api/settings', { brightness: 50 });
const r2 = await post('/api/settings', { brightness: 50 }, { Authorization: 'Bearer ' + tok });
const g1 = await fetch(base + '/api/state');
check(r1.status === 401 && r2.status === 200 && g1.status === 200, `ohne Schlüssel 401, mit Schlüssel 200, Lesen offen (${r1.status}/${r2.status}/${g1.status})`);
// this phone keeps working (it has the token)
await pg.click('[data-act="back"]'); await pg.waitForTimeout(300);
await pg.click('nav button[data-tab="feeder"]'); await pg.waitForTimeout(600);
const n401 = async () => (await board()).log.filter(l => l === '401').length;
let before = await n401();
await pg.click('[data-delay="slow"]'); await pg.waitForTimeout(600);
check(await n401() === before && !(await pg.isVisible('#tokin')), 'dieses Handy ändert weiter (Schlüssel gespeichert)');
// a second phone: refused once, asks for the key, then works
const c2 = await b.newContext({ viewport: { width: 390, height: 844 } });
const p2 = await c2.newPage();
p2.on('pageerror', e => errors.push(String(e)));
await p2.goto(base + '/'); await p2.waitForTimeout(900);
await p2.click('nav button[data-tab="feeder"]'); await p2.waitForTimeout(600);
await p2.click('[data-delay="fast"]'); await p2.waitForTimeout(700);
check(await p2.isVisible('#tokin'), 'zweites Handy: Änderung abgelehnt, Fenster „Zugangsschlüssel“');
await p2.fill('#tokin', tok); await p2.click('[data-act="token-save"]'); await p2.waitForTimeout(500);
before = await n401();
await p2.click('[data-delay="fast"]'); await p2.waitForTimeout(700);
check(!(await p2.isVisible('#tokin')) && await n401() === before, 'zweites Handy: mit Schlüssel geht es');
await c2.close();
// chip learning from the app
await pg.click('#gear'); await pg.waitForTimeout(900);
await pg.click('[data-act="learn"]'); await pg.waitForTimeout(900);
check(/Chip anlernen läuft: noch \d+ s/.test(await pg.textContent('main')), 'Chip anlernen aus der App: Fenster läuft mit Restzeit');
await pg.click('[data-act="learn-stop"]'); await pg.waitForTimeout(900);
check(!/Chip anlernen läuft/.test(await pg.textContent('main')), 'Anlernen abgebrochen');
// Wi-Fi setup: two taps
await pg.click('[data-act="wifi-reset"]'); await pg.waitForTimeout(300);
check(!(await board()).log.includes('wifi_reset'), 'WLAN neu einrichten: erster Tipp startet nichts');
await pg.click('[data-act="wifi-reset"]'); await pg.waitForTimeout(700);
check((await board()).log.includes('wifi_reset'), 'zweiter Tipp: Einrichtungs-WLAN angefordert');
// switch the protection off again
await pg.click('[data-act="token-toggle"]'); await pg.waitForTimeout(800);
check((await post('/api/settings', { brightness: 60 })).status === 200, 'Schutz aus: Änderungen wieder ohne Schlüssel');
check(!errors.length, 'Seitenfehler: ' + (errors.join('; ') || 'keine'));
await b.close();
process.exit(ok ? 0 : 1);
