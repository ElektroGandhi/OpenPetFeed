// Web-App-Test für 3.0.0: Reiter „Tier“ mit Gesundheit (Gewicht, Ernährung mit Nährwert-Ampel nach FEDIAF,
// Sorten mit Packungsangaben und Zusatzstoffen, Zusätze extra, Katzenklo, Medikamente mit Plan und Gabe, Tagebuch mit
// Foto nur mit SD-Karte), Einstellungen hinter dem Zahnrad (SD-Karte formatieren), Spruch ohne Verbindung.
// Läuft gegen den Board-Mock.
import { createRequire } from 'module';
import zlib from 'zlib';
const require = createRequire(process.env.OCF_NODE_MODULES ? process.env.OCF_NODE_MODULES + '/package.json' : import.meta.url);
const { chromium } = require('playwright-core');
const [, , base, chrome] = process.argv;
const board = async () => (await fetch(base + '/__board')).json();
const post = (path, body) => fetch(base + path, { method: 'POST', body: JSON.stringify(body) });
const errors = [];
let ok = true;
const check = (cond, msg) => { console.log((cond ? 'OK   ' : 'FEHL ') + msg); if (!cond) ok = false; };
// a small PNG photo (the app scales it and sends a JPEG)
function png(w = 64, h = 48) {
  const crc = b => { let c, t = []; for (let n = 0; n < 256; n++) { c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
    let x = 0xffffffff; for (const v of b) x = t[(x ^ v) & 0xff] ^ (x >>> 8); return (x ^ 0xffffffff) >>> 0; };
  const chunk = (type, data) => { const l = Buffer.alloc(4); l.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]);
    const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
  const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) raw.set([x * 4, y * 5, 140], y * (w * 3 + 1) + 1 + x * 3);
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w); ihdr.writeUInt32BE(h, 4); ihdr.set([8, 2, 0, 0, 0], 8);
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}

const b = await chromium.launch({ executablePath: chrome });
const ctx = await b.newContext({ viewport: { width: 390, height: 844 } });
const pg = await ctx.newPage();
pg.on('pageerror', e => errors.push(String(e)));
const main = () => pg.textContent('main');
const tier = async () => { await pg.click('nav button[data-tab="tier"]'); await pg.waitForTimeout(900); };
const edit = async () => { if (!(await pg.$('.edithead'))) { await pg.click('[data-act="tier-edit"]'); await pg.waitForTimeout(400); } };   // 3.3: settings page
const view = async () => { if (await pg.$('.edithead')) { await pg.click('.edithead [data-act="tier-edit"]'); await pg.waitForTimeout(400); } };

// Ausgangslage: eine Katze, Kalorien an, Gewicht von Hand
await post('/api/cat', { pet: -1, name: 'Mimi', species: 'cat' });
await post('/api/settings', { kcal_on: true });
await pg.goto(base + '/'); await pg.waitForTimeout(900);
await tier();
let t = await main();
check(/Gewicht/.test(t) && /Ernährung/.test(t) && /Katzenklo/.test(t) && /Tagebuch/.test(t) && !/Medikamente/.test(t) && !(await pg.$('main input, main select')),
      'Reiter Tier: Anzeige mit Gewicht, Ernährung, Katzenklo, Tagebuch; Medikamente aus; keine Eingabefelder');
await edit();
check(/tier1\/klo\/set/.test(t), 'Katzenklo ohne Werte: Hinweis auf die MQTT-Schnittstelle …/tier1/klo/set');
await pg.fill('#wgt', '4,5'); await pg.press('#wgt', 'Tab'); await pg.waitForTimeout(900);
let s = await board();
const today = new Date(); const iso = `${today.getFullYear()}-${String(today.getMonth() + 1).padStart(2, '0')}-${String(today.getDate()).padStart(2, '0')}`;
check(s.pets[0].weight_g === 4500 && s.health['0'].litter[iso] && s.health['0'].litter[iso].weight_g === 4500 && s.health['0'].litter[iso].src === 2,
      'Gewicht 4,5 kg von Hand: Profil und Tageswert (Quelle „von Hand“) am Board');

// Profil (3.1): Kater, kastriert, träge, Freigänger, geboren 2013-05, Körperzustand 7 -> Idealgewicht und Abnehmziel
await pg.click('[data-prof="sex"][data-v="m"]'); await pg.waitForTimeout(600);
await pg.click('[data-prof="neutered"][data-v="ja"]'); await pg.waitForTimeout(600);
await pg.click('[data-prof="activity"][data-v="traege"]'); await pg.waitForTimeout(600);
await pg.click('[data-prof="outdoor"]'); await pg.waitForTimeout(600);
await pg.fill('#birth0', '2013-05'); await pg.press('#birth0', 'Tab'); await pg.waitForTimeout(700);
await pg.click('[data-act="body"][data-p="0"]'); await pg.waitForTimeout(300);
await pg.click('[data-prof="bcs"][data-v="7"]'); await pg.waitForTimeout(900);
s = await board();
const pr = s.pets['0'];
check(pr.details && pr.sex === 'm' && pr.neutered === true && pr.activity === 'traege' && pr.outdoor === true && pr.birth === '2013-05' && pr.bcs === 7,
      `Profil am Board: Kater, kastriert, träge, draußen, 2013-05, BCS 7 (${JSON.stringify({ sex: pr.sex, n: pr.neutered, a: pr.activity, o: pr.outdoor, b: pr.birth, bcs: pr.bcs })})`);
check(pr.ideal_g === 3750 && pr.factor_auto === 80 && pr.goal === 151, `BCS 7 bei 4,5 kg: Idealgewicht 3750 g, Abnehmfaktor 0,8, Ziel 151 kcal (${pr.ideal_g}, ${pr.factor_auto}, ${pr.goal})`);
let it = (await pg.textContent('[data-ideal="0"]')).replace(/\s+/g, ' ');
check(/3,75 kg/.test(it) && /20 % über dem Idealgewicht/.test(it) && /übergewichtig/.test(it), `Anzeige: Idealgewicht 3,75 kg, 20 % darüber, BCS-Beschreibung (${it.slice(0, 140)})`);
t = await main();
check(/Abnehmen/.test(t) && /151 kcal/.test(t), 'Bearbeiten: Rechnung mit Abnehmfaktor');
// genauer messen: Brustumfang 42 cm, Unterschenkel 14 cm -> 35,7 % Körperfett, Idealgewicht aus der Magermasse
await pg.click('summary:has-text("messen")');
await pg.fill('[data-profin="rib_mm"]', '42'); await pg.press('[data-profin="rib_mm"]', 'Tab'); await pg.waitForTimeout(700);
await pg.fill('[data-profin="leg_mm"]', '14'); await pg.press('[data-profin="leg_mm"]', 'Tab'); await pg.waitForTimeout(900);
s = await board();
it = (await pg.textContent('[data-ideal="0"]')).replace(/\s+/g, ' ');
check(s.pets['0'].fat_pct === 35.7 && s.pets['0'].ideal_g === 3617 && /35,7 %/.test(it) && /3,62 kg/.test(it), `Feline BMI: 35,7 % Fett, Idealgewicht 3617 g (${s.pets['0'].fat_pct}, ${s.pets['0'].ideal_g})`);
await pg.click('[data-prof="bcs"][data-v="7"]'); await pg.waitForTimeout(800);
check((await board()).pets['0'].bcs === null, 'BCS nochmal antippen: wieder offen');
await pg.fill('#cond0', 'Arthrose, Nierenschwäche'); await pg.press('#cond0', 'Tab'); await pg.waitForTimeout(800);
await pg.click('.sheet [data-act="close"]'); await pg.waitForTimeout(200);
check((await board()).pets['0'].conditions === 'Arthrose, Nierenschwäche', 'Erkrankungen gespeichert');
await view();
const hp = (await pg.textContent('[data-petcard="0"]')).replace(/\s+/g, ' ');
check(/Kater, kastriert\s*13 Jahre · Senior/.test(hp) && /Mimi/.test(hp) && !/[♂✂]/.test(hp) && /13 Jahre · Senior/.test(hp) && /Geburtstag im Mai/.test(hp) && /Arthrose/.test(hp) && /Nierenschwäche/.test(hp) && /35,7 %/.test(hp) && /ideal 3,62 kg/.test(hp)
      && !(await pg.$('main input')), `Anzeige: „Kater, kastriert“ als Text, Alter, Senior, Geburtstag, Erkrankungen, Körper 35,7 % – keine Felder (${hp.slice(0, 200)})`);
t = await main();
check(/Untergrenze/.test(t) && /nicht alle/.test(t), 'Anzeige: Freigänger-Hinweise bei kcal und Katzenklo');
await edit();

// Sorte mit Packungsangaben: kcal aus den Bestandteilen, Zusatzstoff Taurin, eingefüllt mit Bestandteilen und Bezug
await pg.click('[data-food="0"] >> nth=0'); await pg.waitForTimeout(300);
await pg.fill('#fn', 'Trocken Test');
await pg.click('summary:has-text("Bestandteile von der Packung")');
for (const [id, v] of [['pp', '34'], ['pf', '15'], ['pi', '2,5'], ['pa', '7'], ['pw', '8']]) await pg.fill('#' + id, v);
await pg.click('summary:has-text("Zusatzstoffe")');
await pg.fill('[data-ad="n"][data-i="0"]', 'Taurin'); await pg.fill('[data-ad="v"][data-i="0"]', '1500');
check(await pg.inputValue('#fk') === '364', `kcal aus den Bestandteilen: 3,5·34 + 8,5·15 + 3,5·33,5 = 364 (${await pg.inputValue('#fk')})`);
await pg.click('[data-act="food-own"]'); await pg.waitForTimeout(1000);
s = await board();
const so = s.sorts[0], fe = s.food[0][0];
check(so && so.id >= 1 && so.p === 34 && so.f === 15 && so.fi === 2.5 && so.m === 8 && so.add.length === 1 && so.add[0].n === 'Taurin' && so.add[0].u === 'mg/kg',
      `Sorte am Board mit Packungsangaben (${JSON.stringify(so)})`);
check(fe && fe.p === 34 && fe.f === 15 && fe.parts.length === 1 && fe.parts[0].id === so.id && fe.parts[0].pct === 100,
      'Futter links trägt Bestandteile und Bezug zur Sorte');
// Nährwerte (7 Tage): 5 Mahlzeiten je 4 g links mit dieser Sorte, rechts 5 × 1 g ohne Futter
await tier();
check(!(await pg.$('.edithead')), 'Reiterwechsel schließt „Bearbeiten“');
const nu = (await pg.textContent('[data-nutri="0"]')).replace(/\s+/g, ' ');
check(/Protein\s*93,4 g\s*reicht/.test(nu) && /Fett\s*41,2 g\s*reicht/.test(nu), `Nährwerte je 1000 kcal gegen FEDIAF (Protein 6,8 g / 72,8 kcal → 93,4 g; Fett → 41,2 g): ${nu.slice(0, 160)}`);
check(/Taurin\s*(30|15) mg\/Tag/.test(nu) && /für 80 %/.test(nu), `Zusatzstoff je Tag (20 g × 1500 mg/kg = 30 mg, über die Tage mit Mahlzeiten) und Anteil mit Packungsangaben 80 % (${nu.slice(160, 330)})`);
// Sorte ändern: Fett 16 %, Name und id bleiben
await edit();
await pg.click('[data-food="0"] >> nth=0'); await pg.waitForTimeout(300);
await pg.click('[data-sortedit="0"]'); await pg.waitForTimeout(200);
check(await pg.inputValue('#fn') === 'Trocken Test' && await pg.inputValue('#pf') === '15', 'Ändern: Formular mit den gespeicherten Angaben gefüllt');
await pg.fill('#pf', '16'); await pg.click('[data-act="sort-only"]'); await pg.waitForTimeout(800);
s = await board();
check(s.sorts.length === 1 && s.sorts[0].id === so.id && s.sorts[0].f === 16 && s.food[0].length === 1, 'Nur speichern: Sorte geändert (gleiche id), nichts eingefüllt');
await pg.click('.sheet [data-act="close"]'); await pg.waitForTimeout(150);

// Zusätze extra
await pg.click('[data-act="extras"]'); await pg.waitForTimeout(300);
await pg.fill('[data-ex="name"][data-i="0"]', 'Gelenkpulver'); await pg.fill('[data-ex="amount"][data-i="0"]', '1,5');
await pg.fill('[data-ex="note"][data-i="0"]', 'Grünlippmuschel');
await pg.click('[data-act="extras-save"]'); await pg.waitForTimeout(900);
s = await board();
await view();
check(s.health['0'].extras.length === 1 && s.health['0'].extras[0].amount === 1.5 && s.health['0'].extras[0].unit === 'g' && /Gelenkpulver.*1,5 g\/Tag/s.test(await pg.textContent('[data-nutri="0"]')),
      'Zusatz Gelenkpulver 1,5 g/Tag gespeichert und in den Nährwerten angezeigt');
await edit();

// Medikamente: Schalter, Plan mit zwei Uhrzeiten, Gabe ins Tagebuch
await pg.click('[data-toggle="med_on"]'); await pg.waitForTimeout(1000);
check((await board()).settings.med_on === true && /Pläne bearbeiten/.test(await main()), 'Schalter Medikamente: am Board an, Abschnitt erscheint');
await pg.click('[data-act="meds"]'); await pg.waitForTimeout(300);
await pg.fill('[data-md="name"][data-i="0"]', 'Metacam'); await pg.fill('[data-md="dose"][data-i="0"]', '0,5 ml');
await pg.fill('[data-md="time0"][data-i="0"]', '08:00'); await pg.fill('[data-md="time1"][data-i="0"]', '20:00');
await pg.click('[data-act="meds-save"]'); await pg.waitForTimeout(1000);
await view();
s = await board();
const m0 = s.health['0'].meds[0];
check(m0 && m0.name === 'Metacam' && m0.times.join() === '08:00,20:00' && /^\d{4}-\d\d-\d\d$/.test(m0.start) && m0.end === null, `Plan am Board (${JSON.stringify(m0)})`);
check(/Nächste Gabe|Eine Gabe ist fällig/.test(await pg.textContent('[data-meds="0"]')), 'Plan: nächste oder fällige Gabe angezeigt');
await pg.click('[data-medgive="0"]'); await pg.waitForTimeout(1000);
s = await board();
check(s.diary.some(e => e.kind === 'med' && e.cat === 'Metacam' && e.dose === '0,5 ml') && /Metacam/.test(await pg.textContent('main')), '„Gegeben“: Gabe im Tagebuch (SD-Karte)');
check(!/Eine Gabe ist fällig/.test(await pg.textContent('[data-meds="0"]')), 'nach der Gabe nichts mehr fällig');

// Plan „nur bei Bedarf“ (z. B. Schmerzmittel, keine Dauertherapie): nie fällig, ohne Uhrzeit möglich
await edit();
await pg.click('[data-act="meds"]'); await pg.waitForTimeout(300);
check(await pg.isVisible('[data-md="name"][data-i="0"]') && !(await pg.isVisible('[data-md="name"][data-i="1"]')), 'Pläne: nur der vorhandene Plan sichtbar, leere erst nach „Weiterer Plan“');
await pg.click('[data-act="med-more"]'); await pg.waitForTimeout(200);
await pg.fill('[data-md="name"][data-i="1"]', 'Melosus'); await pg.fill('[data-md="dose"][data-i="1"]', '0,9 ml');
await pg.fill('[data-md="time0"][data-i="1"]', '');
await pg.click('[data-mdod="1"]');
await pg.click('[data-act="meds-save"]'); await pg.waitForTimeout(1000);
await view();
s = await board();
check(s.health['0'].meds[1] && s.health['0'].meds[1].on_demand === true && s.health['0'].meds[1].times.length === 0 && /bei Bedarf/.test(await pg.textContent('[data-meds="0"]')),
      'Plan bei Bedarf ohne Uhrzeit gespeichert und als „bei Bedarf“ angezeigt');
await pg.click('[data-medgive="1"]'); await pg.waitForTimeout(1000);
check((await board()).diary.some(e => e.cat === 'Melosus') && /Letzte Gabe/.test(await pg.textContent('[data-meds="0"]')), 'Gabe bei Bedarf eingetragen, „Letzte Gabe“ angezeigt');

// Katzenklo: zwei Besuche von Home Assistant
await post('/api/litter', { pet: 0, weight_g: 4420, secs: 90, kind: 'urine' });
await post('/api/litter', { pet: 0, weight_g: 4410, secs: 60, kind: 'feces' });
await pg.evaluate(() => load()); await pg.waitForTimeout(1200);
const lt = (await pg.textContent('[data-litter="0"]')).replace(/\s+/g, ' ');
check(/2\s*Besuche heute/.test(lt) && /2× \(1 Urin, 1 Kot\)/.test(lt), `Katzenklo: 2 Besuche heute, 1 Urin, 1 Kot (${lt.slice(0, 120)})`);
check((await board()).pets['0'].weight_g === 4500, 'Klo-Gewicht 4,41 kg ändert das Profil nicht: heute gilt das Gewicht von Hand (4,5 kg)');

// Tagebuch: Auffälligkeit mit Foto, löschen mit zwei Tipps
await pg.click('[data-act="diary-new"]'); await pg.waitForTimeout(300);
await pg.click('[data-dcat="Humpeln"]');
await pg.fill('#dtext', 'Steif nach dem Aufstehen, nach ein paar Schritten gut.');
await pg.setInputFiles('#dphoto', { name: 'bein.png', mimeType: 'image/png', buffer: png() });
await pg.click('[data-act="diary-save"]'); await pg.waitForTimeout(1500);
s = await board();
const de = s.diary.find(e => e.kind === 'obs');
check(de && de.cat === 'Humpeln' && /Steif/.test(de.text) && de.photo && s.photos.includes(de.id), 'Auffälligkeit mit Foto auf der SD-Karte');
check(await pg.isVisible(`[data-diary="${de.id}"] img`), 'Tagebuch zeigt das Foto');
await pg.click(`[data-diarydel="${de.id}"]`); await pg.waitForTimeout(300);
check((await board()).diary.some(e => e.id === de.id), 'Löschen: erster Tipp löscht noch nichts');
await pg.click(`[data-diarydel="${de.id}"]`); await pg.waitForTimeout(900);
check(!(await board()).diary.some(e => e.id === de.id), 'zweiter Tipp: Eintrag und Foto weg');

// Kontrast und Tippflächen: Tier-Seite und die drei Fenster
const AUDIT = () => {
  const rgb = c => (c.match(/[\d.]+/g) || []).map(Number);
  const lum = ([r, g, b]) => [r, g, b].map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }).reduce((a, v, i) => a + v * [0.2126, 0.7152, 0.0722][i], 0);
  const bgOf = el => { for (; el; el = el.parentElement) { const c = rgb(getComputedStyle(el).backgroundColor); if (c.length === 3 || c[3] > 0.5) return c.slice(0, 3); } return [255, 255, 255]; };
  const low = [], small = [];
  for (const el of document.querySelectorAll('#view *, .sheet *')) {
    const r = el.getBoundingClientRect();
    if (!r.width || !r.height) continue;
    if ([...el.childNodes].some(n => n.nodeType === 3 && n.textContent.trim())) {
      const [a, c] = [lum(rgb(getComputedStyle(el).color)), lum(bgOf(el))].sort((x, y) => y - x), ratio = (a + 0.05) / (c + 0.05);
      const fs = parseFloat(getComputedStyle(el).fontSize), big = fs >= 24 || (fs >= 18.66 && +getComputedStyle(el).fontWeight >= 700);
      if (ratio < (big ? 3 : 4.5) && !el.closest('svg')) low.push(`${el.textContent.trim().slice(0, 30)} (${ratio.toFixed(2)})`);
    }
    if (el.matches('button, a, input:not([type=file]), select, textarea, label.btn, .chip') && (r.height < 43.5 || r.width < 43.5) && !el.closest('details:not([open])'))
      small.push(`${el.tagName.toLowerCase()} "${(el.textContent || el.getAttribute('aria-label') || '').trim().slice(0, 20)}" ${Math.round(r.width)}x${Math.round(r.height)}`);
  }
  return { low, small, overflow: document.documentElement.scrollWidth - innerWidth };
};
for (const scheme of ['light', 'dark']) for (const width of [320, 390]) {
  const c2 = await b.newContext({ viewport: { width, height: 760 }, colorScheme: scheme });
  const p2 = await c2.newPage();
  p2.on('pageerror', e => errors.push(String(e)));
  await p2.goto(base + '/'); await p2.waitForTimeout(800);
  await p2.click('nav button[data-tab="tier"]'); await p2.waitForTimeout(1000);
  for (const what of ['Seite', 'diary-new', 'Bearbeiten', 'extras', 'meds', 'body']) {
    const sheetOpen = !['Seite', 'Bearbeiten'].includes(what);
    if (what === 'Bearbeiten') { await p2.click('[data-act="tier-edit"]'); await p2.waitForTimeout(400); }
    else if (sheetOpen) { await p2.click(`[data-act="${what}"]`); await p2.waitForTimeout(300); }
    const a = await p2.evaluate(AUDIT);
    check(!a.low.length && !a.small.length && a.overflow <= 0, `${scheme} ${width}px Tier ${what}: Kontrast, Tippflächen, kein seitliches Scrollen ${a.low.slice(0, 3).join('; ')} ${a.small.slice(0, 3).join('; ')}`);
    if (sheetOpen) { await p2.click('.sheet [data-act="close"]'); await p2.waitForTimeout(200); }
  }
  await c2.close();
}

// ohne SD-Karte: Tagebuch-Hinweis, keine Gabe möglich
await fetch(base + '/__nocard');
await pg.reload(); await pg.waitForTimeout(800); await tier();
t = await main();
check(/braucht eine SD-Karte/.test(t) && /Ohne SD-Karte zählt „Gegeben“/.test(t), 'ohne SD-Karte: Tagebuch-Hinweis, „Gegeben“ zählt trotzdem (mit Erklärung)');
await pg.click('[data-medgive="0"]'); await pg.waitForTimeout(900);
check((await board()).log.includes('med_given'), 'ohne SD-Karte: „Gegeben“ geht an /api/meds/given (kein Tagebuch)');
await fetch(base + '/__card');

// Einstellungen: SD-Karte formatieren (zweimal tippen)
await pg.click('#gear'); await pg.waitForTimeout(900);
await pg.click('[data-act="sd-format"]'); await pg.waitForTimeout(300);
check(!(await board()).log.includes('format'), 'Formatieren: erster Tipp formatiert noch nicht');
await pg.click('[data-act="sd-format"]'); await pg.waitForTimeout(1000);
s = await board();
check(s.log.includes('format') && !s.diary.length, 'zweiter Tipp: SD-Karte formatiert, Tagebuch leer');
await pg.click('[data-act="back"]'); await pg.waitForTimeout(300);

// Medikamente aus: Abschnitt weg
await tier();
await edit();
await pg.click('[data-toggle="med_on"]'); await pg.waitForTimeout(1000);
check(!/Pläne bearbeiten/.test(await main()), 'Medikamente aus: Abschnitt weg');

// ohne Verbindung: ein Spruch mit dem Namen des Tiers statt einer Fehlermeldung
await fetch(base + '/__down');
await pg.evaluate(async () => { await load(); await load(); lastOk = Date.now() - 31000; await load(); }); await pg.waitForTimeout(1500);
check(/Mimi/.test(await pg.textContent('.offline')), `ohne Verbindung: Spruch mit „Mimi“ (${(await pg.textContent('.offline')).slice(0, 90)})`);
await fetch(base + '/__up');

await b.close();
check(!errors.length, 'Seitenfehler: ' + (errors.length ? errors.slice(0, 3).join(' | ') : 'keine'));
process.exit(ok ? 0 : 1);
