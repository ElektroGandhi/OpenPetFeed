// Computes the "Einblicke" statistics with the formulas taken verbatim from web/index.html
// and compares them with the firmware's catstats output: node test_catstats.mjs <events.txt> <c-output.json>
import fs from 'fs';
const [, , evFile, cFile] = process.argv;
const html = fs.readFileSync(new URL('../web/index.html', import.meta.url), 'utf8');
const grab = re => { const m = html.match(re); if (!m) throw new Error('Formel nicht gefunden: ' + re); return m[0]; };
const src = [
  grab(/const ACT = \{[^}]*\};/),
  grab(/const meals = \(\) => [^\n]*/),
  grab(/const eaten = e => [^\n]*/),
  grab(/const EAT_MIN = [^;]*;/),
  grab(/const isMeal = e => [^\n]*/),
  'const all = meals();',
  grab(/const allMeals = all\.filter[^\n]*/),
  grab(/const sumL = [^\n]*/),
  grab(/const sumR = [^\n]*/),
  grab(/const lidCycles = [^\n]*/),
  grab(/const avgDur = [^\n]*/),
  grab(/const longest = [^\n]*/),
].join('\n');
const events = fs.readFileSync(evFile, 'utf8').trim().split('\n').map(l => {
  const [a, secs, lf, lt, rf, rt] = l.split(' ').map(Number);
  return { action: a, secs, l_from: lf / 10, l_to: lt / 10, r_from: rf / 10, r_to: rt / 10 };
});
const web = new Function('events', src + `
  return { visits: all.length, meals: allMeals.length, lid_cycles: lidCycles, sum_l: sumL, sum_r: sumR,
           min: amounts.length ? Math.min(...amounts) : 0, max: amounts.length ? Math.max(...amounts) : 0,
           avg_secs: avgDur, longest };`)(events);
const c = JSON.parse(fs.readFileSync(cFile, 'utf8'));
let ok = true;
for (const k of Object.keys(web)) {
  const same = Math.abs(web[k] - c[k]) < 0.051;
  if (!same) ok = false;
  console.log(`${same ? 'OK  ' : 'FEHL'} ${k.padEnd(11)} web=${+web[k].toFixed(3)}  display=${c[k]}`);
}
process.exit(ok ? 0 : 1);
