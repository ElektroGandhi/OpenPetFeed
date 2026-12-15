#!/usr/bin/env node
// Checks the translations of the web app (web/index.html, since 3.9).
//   node tools/check_i18n_web.mjs          all languages in I18N
//   node tools/check_i18n_web.mjs fr       only French (e.g. while adding it)
// German is the key: every t('…') in the code must have an entry in each language object of I18N, and both sides must
// use the same {placeholders}. Errors end with exit code 1. An entry that no t('…') uses is only a warning, unless the
// same German text is a plain '…' string in the code (tables that stay German and are shown with t(value), e.g. the
// diary kinds, units and guide values).
import fs from 'fs';
import path from 'path';
import vm from 'vm';
import { fileURLToPath } from 'url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const html = fs.readFileSync(path.join(root, 'web', 'index.html'), 'utf8');
const js = html.slice(html.indexOf('<script>') + 8, html.lastIndexOf('</script>'));
const block = (start) => {   // source of `const NAME = ...;` up to the first line that is only "};" or ends in "];"
  const a = js.indexOf(start);
  if (a < 0) return null;
  const rest = js.slice(a);
  const end = start.includes('I18N') ? rest.indexOf('\n};') + 3 : rest.indexOf(';\n') + 1;
  return rest.slice(0, end);
};
const evalConst = (src, name) => vm.runInNewContext(src.replace(/^const /, 'var ') + `\n${name};`);
const i18nSrc = block('const I18N = {'), langsSrc = block('const LANGS = ');
if (!i18nSrc || !langsSrc) { console.error('FEHLER: const I18N / const LANGS nicht gefunden'); process.exit(1); }
const I18N = evalConst(i18nSrc, 'I18N'), LANGS = evalConst(langsSrc, 'LANGS');

// the code without the dictionary: keys in t('…') and plain '…' strings
const code = js.replace(i18nSrc, '');
const unq = s => vm.runInNewContext(`'${s}'`);
const keys = new Set([...code.matchAll(/\bt\('((?:[^'\\]|\\.)*)'/g)].map(m => unq(m[1])));
// texts the board sends in German and the app translates with t(value): the fill-target reasons (main/fill.c)
const fillSrc = fs.readFileSync(new URL('../main/fill.c', import.meta.url), 'utf8');
for (const m of fillSrc.matchAll(/why = "((?:[^"\\]|\\.)*)"/g)) keys.add(m[1]);
const literals = new Set([...code.matchAll(/'((?:[^'\\\n]|\\.)*)'/g)].map(m => { try { return unq(m[1]); } catch (e) { return null; } }));
const ph = s => [...s.matchAll(/\{(\w+)\}/g)].map(m => m[1]).sort().join(',');

let errors = 0, warnings = 0;
const err = m => { console.log('FEHLER   ' + m); errors++; };
const warn = m => { console.log('WARNUNG  ' + m); warnings++; };
const only = process.argv[2];
const langs = Object.keys(I18N).filter(l => !only || l === only);
if (only && !I18N[only]) err(`Sprache „${only}“ hat kein Objekt in I18N`);
for (const [l] of LANGS) if (l !== 'de' && !I18N[l]) err(`LANGS nennt „${l}“, aber I18N hat kein Objekt dafür`);
for (const l of Object.keys(I18N)) if (!LANGS.some(([x]) => x === l)) err(`I18N.${l} fehlt in LANGS (die Auswahl zeigt die Sprache nicht)`);

for (const l of langs) {
  const dict = I18N[l];
  for (const k of keys) {
    if (!(k in dict)) { err(`${l}: keine Übersetzung für '${k}'`); continue; }
    if (typeof dict[k] !== 'string' || !dict[k].trim()) { err(`${l}: leere Übersetzung für '${k}'`); continue; }
    if (ph(k) !== ph(dict[k])) err(`${l}: Platzhalter verschieden – '${k}' {${ph(k)}} / '${dict[k]}' {${ph(dict[k])}}`);
  }
  for (const k of Object.keys(dict)) {
    if (keys.has(k)) continue;
    if (literals.has(k)) { if (ph(k) !== ph(dict[k])) err(`${l}: Platzhalter verschieden – '${k}'`); continue; }
    warn(`${l}: '${k}' wird im Code nicht benutzt`);
  }
  console.log(`${l}: ${keys.size} Schlüssel im Code, ${Object.keys(dict).length} Einträge`);
}
console.log(errors ? `${errors} Fehler, ${warnings} Warnungen` : `OK (${warnings} Warnungen)`);
process.exit(errors ? 1 : 0);
