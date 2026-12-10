// Calories: board (main/kcal.c, output of tools/test_kcal.c) = web app (web/index.html, KCAL-BEGIN..KCAL-END)
import fs from 'fs';
const html = fs.readFileSync(new URL('../web/index.html', import.meta.url), 'utf8');
const src = html.match(/KCAL-BEGIN[\s\S]*?\*\/([\s\S]*?)\/\* KCAL-END \*\//)[1];
const eaten = e => Math.round((Math.max(0, e.l_from - e.l_to) + Math.max(0, e.r_from - e.r_to)) * 10) / 10;
const eatenL = e => Math.max(0, e.l_from - e.l_to), eatenR = e => Math.max(0, e.r_from - e.r_to);
const { kcalGoal, kcalAt, kcalOf, energyME, kcalFat10, kcalIdeal, kcalFactor, kcalGoalAuto, kcalFillSplit, kcalFillNow } = new Function('eaten', 'eatenL', 'eatenR', src + '; return { kcalGoal, kcalAt, kcalOf, energyME, kcalFat10, kcalIdeal, kcalFactor, kcalGoalAuto, kcalFillSplit, kcalFillNow };')(eaten, eatenL, eatenR);
let nfill = 0;
let nprof = 0;
const rows = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
let bad = 0, n = 0;
for (const r of rows) {
  n++;
  if ('now' in r) {   // fill targets for now (board 1.10.5 = app 3.5)
    nfill++;
    const got = kcalFillNow(...r.now), want = r.ok ? r.r : null;
    if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; if (bad < 6) console.log(`FEHL Füllziel jetzt ${JSON.stringify(r)}: App ${JSON.stringify(got)}`); }
    continue;
  }
  if ('fill' in r) {   // fill targets (board 1.10.0 = app 3.4)
    nfill++;
    const got = kcalFillSplit(...r.fill), want = r.ok ? r.r : null;
    if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; if (bad < 6) console.log(`FEHL Füllziel ${JSON.stringify(r)}: App ${JSON.stringify(got)}`); }
    continue;
  }
  if ('auto' in r) {   // profile: ideal weight, factor, goal (board 1.8.0 = app 3.1)
    nprof++;
    const [species, neutered, activity, outdoor, bcs, age_m, rib_mm, leg_mm] = r.p, p = { species, neutered, activity, outdoor, bcs, age_m, rib_mm, leg_mm };
    const id = kcalIdeal(r.pw, p), got = [kcalFat10(rib_mm, leg_mm), id, kcalFactor(p, r.pw, id), kcalGoalAuto(r.pw, p)];
    if (got.join() !== [r.fat10, r.ideal, r.fac, r.auto].join()) { bad++; if (bad < 6) console.log(`FEHL Profil ${JSON.stringify(r)}: App ${got.join()}`); }
    continue;
  }
  if ('goal' in r) {
    const js = kcalGoal(r.w, r.f);
    if (js !== r.goal) { bad++; console.log(`FEHL Ziel ${r.w} g x ${r.f} %: Board ${r.goal}, App ${js}`); }
    continue;
  }
  // a meal of l10/r10 tenths of a gram with food kl10/kr10 (kcal/100 g * 10); food 0 = unknown on both sides
  const e = { t: 100, l_from: r.l10 / 10, l_to: 0, r_from: r.r10 / 10, r_to: 0 };
  const food = [r.kl10 ? [{ since: 0, kcal: r.kl10 / 10 }] : [], r.kr10 ? [{ since: 0, kcal: r.kr10 / 10 }] : []];   // one feeder
  const js = kcalOf(e, food);
  const unknown = (r.l10 > 0 && !r.kl10) || (r.r10 > 0 && !r.kr10);
  if (unknown ? js !== null : Math.abs(js - r.k10 / 10) > 0.051) { bad++; console.log(`FEHL Mahlzeit ${JSON.stringify(r)}: App ${js}`); }
}
// food history of a feeder's bowl (same rule as pets_kcal10_at in main/pets.c): before the first entry the first
// food, from `since` on (inclusive) the new one; a meal at another feeder counts with that feeder's food
const hist = [[{ since: 1000, kcal: 375 }, { since: 5000, kcal: 390 }, { since: 9000, kcal: 0 }], [{ since: 1000, kcal: 77 }]];
for (const [t, want] of [[10, 375], [1000, 375], [4999, 375], [5000, 390], [8999, 390], [9000, 0], [99999, 0]]) {
  n++;
  if (kcalAt(hist, 0, t) !== want) { bad++; console.log(`FEHL Futterverlauf t=${t}: App ${kcalAt(hist, 0, t)}, erwartet ${want}`); }
}
const meal = t => ({ t, l_from: 20, l_to: 10, r_from: 0, r_to: 0 });
n += 4;
if (kcalOf(meal(4000), hist) !== 37.5 || kcalOf(meal(6000), hist) !== 39 || kcalOf(meal(6000), [[{ since: 0, kcal: 347 }], []]) !== 34.7) {
  bad++; console.log(`FEHL Mahlzeit mit Futterwechsel: ${kcalOf(meal(4000), hist)}, ${kcalOf(meal(6000), hist)}, ${kcalOf(meal(6000), [[{ since: 0, kcal: 347 }], []])}`);
}
if (kcalOf(meal(9500), hist) !== null) { bad++; console.log('FEHL Futter 0 kcal muss „unbekannt“ sein'); }
// FEDIAF: worked example from the web test, and refusal of impossible values
const me = energyME(11, 5, 0.5, 2, 80), bad1 = energyME(60, 40, 5, 5, 10), bad2 = energyME(30, 10, NaN, 7, 9);
if (me !== 86 || bad1 !== null || bad2 !== null) { bad++; console.log(`FEHL Energieformel: ${me}, ${bad1}, ${bad2}`); }
console.log(bad ? `${bad} von ${n + 1} Abweichungen` : `OK   ${n} Fälle (davon ${nprof} Profile mit Idealgewicht und Faktor, ${nfill} Füllziele): Board und App rechnen gleich, Futterverlauf je Napf und Energieformel ok`);
process.exit(bad ? 1 : 0);
