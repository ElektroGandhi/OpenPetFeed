#!/usr/bin/env python3
"""Baut die Futterdatenbank web/futter.json (Hund und Katze, trocken, nass, Snack) aus dem Gesamtexport von
Open Pet Food Facts (ODbL). Lädt den Export einmal nach build/opff.jsonl.gz.

  python3 tools/futter/futter_bauen.py            # lädt, falls nötig, und baut
  python3 tools/futter/futter_bauen.py --bericht  # dazu eine Liste der verworfenen Einträge mit Grund

Energie (umsetzbare Energie, ME) nach den modifizierten Atwater-Faktoren (NRC 2006, FEDIAF Nutritional Guidelines):
  ME [kcal/100 g] = 3,5 x Rohprotein + 8,5 x Rohfett + 3,5 x NfE,   NfE = 100 - Protein - Fett - Faser - Asche - Feuchte
Stufen:
  berechnet  alle fünf Bestandteile deklariert, ME aus der Formel
  geprüft    Herstellerangabe kcal/100 g übernommen, wenn sie höchstens 12 % von der Formel abweicht (auch nach Umrechnung
             kJ -> kcal oder je kg -> je 100 g, häufige Eingabefehler); fehlende
             Asche/Feuchte dafür mit typischen Werten (trocken 7 % / 9 %, nass 2 % / 80 %, Snack 6 % / 14 %)
Alles andere (unvollständig, unplausibel, widersprüchlich) kommt nicht in die Datenbank.
"""
import gzip, json, os, statistics, sys, urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), '..', '..'))
DUMP = os.path.join(ROOT, 'build', 'opff.jsonl.gz')
OUT = os.path.join(ROOT, 'web', 'futter.json')
URL = 'https://static.openpetfoodfacts.org/data/openpetfoodfacts-products.jsonl.gz'

TYPISCH = {'trocken': (7.0, 9.0), 'nass': (2.0, 80.0), 'snack': (6.0, 14.0)}     # Asche, Feuchte in %
PLAUSIBEL = {'trocken': (280, 480), 'nass': (50, 160), 'snack': (150, 480)}       # kcal/100 g
SNACK_WORTE = ('biscuit', 'treat', 'snack', 'friandise', 'leckerli', 'milk', 'lait', 'milch', 'stick', 'kau')


def laden():
    if not os.path.exists(DUMP):
        os.makedirs(os.path.dirname(DUMP), exist_ok=True)
        print('lade', URL)
        req = urllib.request.Request(URL, headers={'User-Agent': 'OpenCatFeed-Futterdatenbank/1.0 (Open-Source-Projekt)'})
        with urllib.request.urlopen(req, timeout=600) as r, open(DUMP, 'wb') as f:
            f.write(r.read())
    with gzip.open(DUMP, 'rt', encoding='utf-8') as f:
        for line in f:
            yield json.loads(line)


def naehrwerte(p):
    out = {}
    for s in ((p.get('nutrition') or {}).get('input_sets') or []):
        if s.get('per') != '100g':
            continue
        for k, v in (s.get('nutrients') or {}).items():
            if isinstance(v, dict) and isinstance(v.get('value'), (int, float)) and k not in out:
                out[k] = float(v['value'])
    return out


def wert(n, *namen):
    for k in namen:
        if k in n:
            return n[k]
    return None


def art_von(tags):
    if 'en:cat-food' in tags and 'en:dog-food' not in tags:
        return 'katze'
    if 'en:dog-food' in tags and 'en:cat-food' not in tags:
        return 'hund'
    return None


TROCKEN_WORTE = ('croquette', 'trocken', 'dry', 'kibble', 'brokken', 'crocchette', 'pienso', 'karma sucha')
NASS_WORTE = ('pâtée', 'patee', 'pate', 'pâté', 'nass', 'wet', 'gelee', 'jelly', 'gravy', 'sauce', 'terrine', 'mousse',
              'häppchen', 'pouch', 'filet', 'bouchée', 'bouchees', 'emincé', 'mini filets', 'ragout', 'ragoût', 'in jus')


def typ_von(tags, name, feuchte, protein=None, fett=None):
    text = ' '.join(tags).lower() + ' ' + name.lower()
    if any(w in text for w in SNACK_WORTE):
        return 'snack'
    if feuchte is not None:
        return 'trocken' if feuchte <= 14 else 'nass' if feuchte >= 60 else None
    if any(t.startswith('en:dry-') for t in tags) or any(w in text for w in TROCKEN_WORTE):
        return 'trocken'
    if any(t.startswith('en:wet-') for t in tags) or any(w in text for w in NASS_WORTE):
        return 'nass'
    if protein is not None and fett is not None:   # Nassfutter hat wegen ~80 % Wasser wenig Protein und Fett
        if protein <= 16 and fett <= 12:
            return 'nass'
        if protein >= 20:
            return 'trocken'
    return None


def me(P, F, Fi, A, M):
    nfe = 100.0 - P - F - Fi - A - M
    return 3.5 * P + 8.5 * F + 3.5 * nfe, nfe


def name_von(p):
    for k in ('product_name_de', 'product_name', 'product_name_en', 'product_name_fr'):
        v = (p.get(k) or '').strip()
        if v:
            return v
    return ''


def bauen(bericht=False):
    eintraege, weg = [], []
    for p in laden():
        tags = set(p.get('categories_tags') or [])
        art = art_von(tags)
        if not art:
            continue
        name = name_von(p)
        marke = (p.get('brands') or '').split(',')[0].strip()
        if not name:
            weg.append((p.get('code'), 'ohne Namen')); continue
        n = naehrwerte(p)
        P, F, Fi = wert(n, 'crude-protein', 'proteins'), wert(n, 'crude-fat', 'fat'), wert(n, 'crude-fibre', 'fiber')
        A, M = wert(n, 'crude-ash', 'ash'), wert(n, 'moisture')
        dekl = wert(n, 'energy-kcal')
        typ = typ_von(tags, name, M, P, F)
        if typ is None:
            weg.append((p.get('code'), 'Typ unklar')); continue
        if None in (P, F, Fi):
            weg.append((p.get('code'), 'Protein/Fett/Faser fehlen')); continue
        if P < 4 or any(v < 0 for v in (P, F, Fi)):
            weg.append((p.get('code'), f'unplausibel P={P} F={F}')); continue
        lo, hi = PLAUSIBEL[typ]
        if A is not None and M is not None:
            kcal, nfe = me(P, F, Fi, A, M)
            stufe = 'berechnet'
            if nfe < -0.5:
                weg.append((p.get('code'), f'Bestandteile über 100 % ({100 - nfe:.0f} %)')); continue
        else:
            a0, m0 = TYPISCH[typ]
            schaetz, nfe = me(P, F, Fi, A if A is not None else a0, M if M is not None else m0)
            if dekl is None or nfe < -0.5:
                weg.append((p.get('code'), 'Asche/Feuchte fehlen, keine Herstellerangabe')); continue
            for teiler in (1.0, 4.184, 10.0, 41.84):   # oft kJ statt kcal oder je kg statt je 100 g eingetragen
                if abs(dekl / teiler - schaetz) <= 0.12 * schaetz:
                    dekl /= teiler
                    break
            if abs(dekl - schaetz) > 0.12 * schaetz:
                weg.append((p.get('code'), f'Herstellerangabe {dekl:.0f} passt nicht zur Formel {schaetz:.0f}')); continue
            kcal, stufe = dekl, 'geprüft'
        if not lo <= kcal <= hi:
            weg.append((p.get('code'), f'{kcal:.0f} kcal/100 g außerhalb {lo}–{hi} ({typ})')); continue
        e = {'n': name[:60], 'm': marke[:30], 'a': art, 't': typ, 'k': round(kcal), 's': stufe, 'c': p.get('code')}
        if 'en:germany' in (p.get('countries_tags') or []):
            e['de'] = 1
        eintraege.append(e)
    # Richtwerte: Median der aufgenommenen Einträge je Art und Typ (mindestens 3)
    richt = []
    for art in ('katze', 'hund'):
        for typ in ('trocken', 'nass', 'snack'):
            ks = [e['k'] for e in eintraege if e['a'] == art and e['t'] == typ]
            if len(ks) >= 3:
                richt.append({'n': f'Richtwert {typ} ({len(ks)} Sorten)', 'm': '', 'a': art, 't': typ,
                              'k': round(statistics.median(ks)), 's': 'richtwert'})
    eintraege.sort(key=lambda e: (e['a'], e['t'], -e.get('de', 0), e['m'].lower(), e['n'].lower()))
    daten = {
        'quelle': 'Open Pet Food Facts (openpetfoodfacts.org), Datenbanklizenz ODbL 1.0; Energie nachgerechnet '
                  '(modifizierte Atwater-Faktoren, FEDIAF/NRC) - siehe tools/futter/futter_bauen.py',
        'lizenz': 'ODbL-1.0', 'stand': os.path.getmtime(DUMP) // 86400 * 86400,
        'felder': {'n': 'Name', 'm': 'Marke', 'a': 'Art (katze/hund)', 't': 'Typ (trocken/nass/snack)',
                   'k': 'kcal je 100 g', 's': 'Stufe (berechnet/geprüft/richtwert)', 'c': 'Strichcode', 'de': 'in Deutschland verkauft'},
        'futter': richt + eintraege,
    }
    with open(OUT, 'w', encoding='utf-8') as f:
        json.dump(daten, f, ensure_ascii=False, separators=(',', ':'))
    zaehl = {}
    for e in eintraege:
        zaehl[(e['a'], e['t'], e['s'])] = zaehl.get((e['a'], e['t'], e['s']), 0) + 1
    print(f'{OUT}: {len(eintraege)} Sorten + {len(richt)} Richtwerte, {os.path.getsize(OUT) // 1024} KB')
    for k in sorted(zaehl):
        print('  ', *k, zaehl[k])
    for r in richt:
        print('  ', r['a'], r['n'], r['k'], 'kcal/100 g')
    print('verworfen:', len(weg))
    if bericht:
        gruende = {}
        for _, g in weg:
            g = g.split(' ')[0] if g[0].isdigit() else g.split('(')[0].split('=')[0]
            gruende[g] = gruende.get(g, 0) + 1
        for g, c in sorted(gruende.items(), key=lambda x: -x[1]):
            print(f'   {c:5d}  {g}')


if __name__ == '__main__':
    bauen('--bericht' in sys.argv)
