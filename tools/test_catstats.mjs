// Computes the "Einblicke" statistics with the formulas taken verbatim from web/index.html
// and compares them with the firmware's catstats output: node test_catstats.mjs <events.txt> <c-output.json> [named]
import fs from 'fs';
const [, , evFile, cFile, named] = process.argv;
const html = fs.readFileSync(new URL('../web/index.html', import.meta.url), 'utf8');
const grab = re => { const m = html.match(re); if (!m) throw new Error('Formel nicht gefunden: ' + re); return m[0]; };
const src = [
  grab(/const ACT = \{[^}]*\};/),
  grab(/const petOf = [^\n]*/),
  grab(/const isMine = [^\n]*/),
  grab(/const isVisit = [^\n]*/),
  grab(/const meals = \(\) => [^\n]*/),
  grab(/const eaten = e => [^\n]*/),
  grab(/const EAT_MIN = [^;]*;/),
  grab(/const isMeal = e => [^\n]*/),
  grab(/const eatenL = [^\n]*/),
  grab(/\/\* FAV-BEGIN[\s\S]*?\/\* FAV-END \*\//),
  'const all = meals();',
  'const fv = favourite(events);',
  grab(/const allMeals = all\.filter[^\n]*/),
  grab(/const sumL = [^\n]*/),
  grab(/const sumR = [^\n]*/),
  grab(/const lidCycles = [^\n]*/),
  grab(/const avgDur = [^\n]*/),
  grab(/const longest = [^\n]*/),
].join('\n');
// as /api/events delivers them: net weights >= 0, big bowl = left + right, newest first, chip as 14 hex digits
const OWN = '0102030405e8c1', OTHER = '0a0b0c0d0e9f21';
// the board's rule (main/pets.c pets_meal_pet), one animal Milow: her chip -> 0; an unknown chip is strange once
// a chip belongs to her, before that it counts like a meal without a chip (-> the only animal)
const pets = [{ pet: 0, name: 'Milow' }];
const petById = id => pets.find(p => p.pet === id);
const events = fs.readFileSync(evFile, 'utf8').trim().split('\n').map(l => {
  const [t, big, chip, a, secs, ...w] = l.split(' ').map(Number);
  let [lf, lt, rf, rt] = w.map(v => Math.max(0, v) / 10);
  if (big) { lf += rf; lt += rt; rf = rt = 0; }
  const e = { t, action: a, secs, l_from: lf, l_to: lt, r_from: rf, r_to: rt };
  if (big) e.big = 1;
  if (chip) e.chip = chip === 1 ? OWN : OTHER;
  e.pet = named && chip && chip !== 1 ? -1 : 0;
  return e;
}).reverse();
const web = new Function('events', 'pets', 'petById', src + `
  return { visits: all.length, meals: allMeals.length, lid_cycles: lidCycles, sum_l: sumL, sum_r: sumR,
           min: amounts.length ? Math.min(...amounts) : 0, max: amounts.length ? Math.max(...amounts) : 0,
           avg_secs: avgDur, longest, fav: fv.bowl, fav_avg: fv.avg };`)(events, pets, petById);
const c = JSON.parse(fs.readFileSync(cFile, 'utf8'));
let ok = true;
for (const k of Object.keys(web)) {
  const same = Math.abs(web[k] - c[k]) < 0.051;
  if (!same) ok = false;
  console.log(`${same ? 'OK  ' : 'FEHL'} ${k.padEnd(11)} web=${+web[k].toFixed(3)}  display=${c[k]}`);
}
process.exit(ok ? 0 : 1);
