// Übernahme: alter Browser hat Name/Foto nur lokal, Board ist leer -> wird hochgeladen.
import { createRequire } from 'module';
import fs from 'fs';
// playwright-core: 'npm i playwright-core' hier im Ordner, oder OCF_NODE_MODULES=<Ordner mit node_modules>
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome, img] = process.argv;
const dataUrl = 'data:image/jpeg;base64,' + fs.readFileSync(img).toString('base64');
const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext();
await ctx.addInitScript(([d]) => { localStorage.setItem('ocf.name', JSON.stringify('Felix')); localStorage.setItem('ocf.photo', JSON.stringify(d)); }, [dataUrl]);
const pg = await ctx.newPage();
const errors = []; pg.on('pageerror', e => errors.push(String(e)));
await pg.goto(base + '/'); await pg.waitForTimeout(2000);
const s = await (await fetch(base + '/__board')).json();
const ok = s.name === 'Felix' && s.jpg_len > 0 && s.thumb_len === 18432 && !errors.length;
console.log((ok ? 'OK   ' : 'FEHL ') + `alte Browserdaten aufs Board übernommen: name=${s.name}, jpg=${s.jpg_len}, thumb=${s.thumb_len}, Fehler=${errors.length}`);
await b.close();
process.exit(ok ? 0 : 1);
