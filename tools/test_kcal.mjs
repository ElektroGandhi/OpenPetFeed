// Calories: board (main/kcal.c, output of tools/test_kcal.c) = web app (web/index.html, KCAL-BEGIN..KCAL-END)
import fs from 'fs';
const html = fs.readFileSync(new URL('../web/index.html', import.meta.url), 'utf8');
const src = html.match(/KCAL-BEGIN[\s\S]*?\*\/([\s\S]*?)\/\* KCAL-END \*\//)[1];
const eaten = e => Math.round((Math.max(0, e.l_from - e.l_to) + Math.max(0, e.r_from - e.r_to)) * 10) / 10;
const eatenL = e => Math.max(0, e.l_from - e.l_to), eatenR = e => Math.max(0, e.r_from - e.r_to);
const { kcalGoal, kcalOf, energyME } = new Function('eaten', 'eatenL', 'eatenR', src + '; return { kcalGoal, kcalOf, energyME };')(eaten, eatenL, eatenR);
const rows = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
let bad = 0, n = 0;
for (const r of rows) {
  n++;
  if ('goal' in r) {
    const js = kcalGoal(r.w, r.f);
    if (js !== r.goal) { bad++; console.log(`FEHL Ziel ${r.w} g x ${r.f} %: Board ${r.goal}, App ${js}`); }
    continue;
  }
  // a meal of l10/r10 tenths of a gram with food kl10/kr10 (kcal/100 g * 10); food 0 = unknown on both sides
  const e = { t: 100, l_from: r.l10 / 10, l_to: 0, r_from: r.r10 / 10, r_to: 0 };
  const c = { food: [r.kl10 ? [{ since: 0, kcal: r.kl10 / 10 }] : [], r.kr10 ? [{ since: 0, kcal: r.kr10 / 10 }] : []] };
  const js = kcalOf(e, c);
  const unknown = (r.l10 > 0 && !r.kl10) || (r.r10 > 0 && !r.kr10);
  if (unknown ? js !== null : Math.abs(js - r.k10 / 10) > 0.051) { bad++; console.log(`FEHL Mahlzeit ${JSON.stringify(r)}: App ${js}`); }
}
// FEDIAF: worked example from the web test, and refusal of impossible values
const me = energyME(11, 5, 0.5, 2, 80), bad1 = energyME(60, 40, 5, 5, 10), bad2 = energyME(30, 10, NaN, 7, 9);
if (me !== 86 || bad1 !== null || bad2 !== null) { bad++; console.log(`FEHL Energieformel: ${me}, ${bad1}, ${bad2}`); }
console.log(bad ? `${bad} von ${n + 1} Abweichungen` : `OK   ${n} Fälle: Board und App rechnen gleich (kcal je Mahlzeit, Tagesziel), Energieformel ok`);
process.exit(bad ? 1 : 0);
