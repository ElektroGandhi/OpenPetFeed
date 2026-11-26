"""Lässt Bambu Studio (CLI) selbst ein natives Projekt bauen: STL-Teile -> Objekte mit Filament je Teil,
farbige Filament-Presets, Drucker+Prozess, slicen, als Projekt-3MF exportieren."""
import json, os, subprocess, sys, glob
import numpy as np
import os as _os
# Arbeitsordner mit entpacktem Bambu-Studio-AppImage (squashfs-root/), stubs/, gl/, proj/ (siehe README.md)
B = _os.environ.get('BAMBU_WORK', _os.path.expanduser('~/bambu-work'))
STL = sys.argv[1]
printer = sys.argv[2]          # X1C | P1S | A1
out = sys.argv[3]
BLOCK = sys.argv[4] if len(sys.argv) > 4 else None   # Ordner mit Stützensperren (export3.py: out/sperre)
P = f'{B}/squashfs-root/resources/profiles/BBL'
MACH = {'X1C': 'Bambu Lab X1 Carbon 0.4 nozzle', 'P1S': 'Bambu Lab P1S 0.4 nozzle', 'A1': 'Bambu Lab A1 0.4 nozzle'}[printer]
PROC = {'X1C': '0.20mm Standard @BBL X1C', 'P1S': '0.20mm Standard @BBL X1C', 'A1': '0.20mm Standard @BBL A1'}[printer]
FARBE = sys.argv[5] if len(sys.argv) > 5 else None   # Farbe der Druckplatte (Steckteile: eine Farbe je Platte)
SLOT = {'braun': 1, 'schwarz': 2, 'weiss': 3, 'beige': 4}   # Reihenfolge wie flatten_presets.COLORS / AMS-Slots
files = sorted(glob.glob(f'{STL}/*.stl'))
farbe_von = lambda f: os.path.basename(f)[:-4].rsplit('_', 1)[-1]
# Mischplatte: Teile in mehreren Farben (Kopf und Körper mit gedruckten Farben unten) -> alle Filamente laden,
# jedes Teil bekommt seinen AMS-Slot
MISCH = FARBE is not None and any(farbe_von(f) != FARBE for f in files)
# Steckteil-Platte: schwarze, weiße, beige Teile nacheinander (Druckreihenfolge "nach Objekt"): je Teil ein
# Farbwechsel, kein Reinigungsturm. Die Anordnung übernimmt Bambu Studio (hält den Abstand für den Druckkopf ein)
SEQ = FARBE == 'steckteile'
onames = sorted({os.path.basename(f)[:-4].split('__')[0] for f in files},
                key=lambda n: (n not in ('Kater_Koerper', 'Kater_Kopf'), n))
OBJ = {n: i + 1 for i, n in enumerate(onames)}

def stl_bbox(fn):
    import struct, numpy as np
    b = open(fn, 'rb').read(); nt = struct.unpack('<I', b[80:84])[0]
    v = np.frombuffer(b[84:84 + nt * 50], dtype=np.dtype([('n', '<3f4'), ('v', '<9f4'), ('a', '<u2')]))['v'].reshape(-1, 3)
    return v.min(0), v.max(0)
# feste Plätze statt automatischer Anordnung: 14 mm Luft, damit Baumstützen nicht an Nachbarteile stoßen
GAP, BED, X0, Y0 = 14.0, 245.0, 30.0, 35.0   # vorn links ist bei X1C/P1S gesperrt (Abschneider)
size = {}
for f in files:
    on = os.path.basename(f)[:-4].split('__')[0]; lo, hi = stl_bbox(f)
    a_, b_ = size.get(on, (lo, hi)); size[on] = (np.minimum(a_, lo), np.maximum(b_, hi)) if on in size else (lo, hi)
import numpy as np
POS = {}; x, y, row = X0, Y0, 0.0
for on in onames:
    lo, hi = size[on]; w, h = float(hi[0] - lo[0]), float(hi[1] - lo[1])
    neue_reihe = MISCH and on not in ('Kater_Koerper', 'Kater_Kopf') and x > X0 and POS.get('_reihe') is None
    if x + w > BED or neue_reihe:   # Mischplatte: kleine Teile in die zweite Reihe (rechts steht der Reinigungsturm)
        x, y, row = X0, y + row + GAP, 0.0
        if neue_reihe: POS['_reihe'] = True
    POS[on] = (x + w / 2 - float((lo[0] + hi[0]) / 2), y + h / 2 - float((lo[1] + hi[1]) / 2))
    x += w + GAP; row = max(row, h)
objs = []
for f in files:
    oname, pname = os.path.basename(f)[:-4].split('__')
    o = {'path': f, 'count': 1, 'filaments': [SLOT[farbe_von(f)] if MISCH else 1], 'assemble_index': [OBJ[oname]],
         'pos_x': [POS[oname][0]], 'pos_y': [POS[oname][1]], 'pos_z': [0.0]}
    objs.append(o)
# Stützensperren als Teil des jeweiligen Objekts: keine Stützen in geschlossenen Hohlräumen
# (Teiltyp-Namen wie in Bambu-3MF: normal_part, modifier_part, negative_part, support_blocker, support_enforcer -
#  ein unbekannter Name wird stillschweigend zum normalen, gedruckten Teil!)
for f in sorted(glob.glob(f'{BLOCK}/*__*.stl')) if BLOCK and os.path.isdir(BLOCK) else []:
    oname = os.path.basename(f)[:-4].split('__')[0]
    if oname not in OBJ: continue
    objs.append({'path': f, 'count': 1, 'filaments': [1], 'assemble_index': [OBJ[oname]], 'subtype': 'support_blocker',
                 'pos_x': [POS[oname][0]], 'pos_y': [POS[oname][1]], 'pos_z': [0.0]})
os.makedirs(out, exist_ok=True)
json.dump({f'assemble_{i}': n for n, i in OBJ.items()}, open(f'{out}/names.json', 'w'), indent=1)
if MISCH: open(f'{out}/misch', 'w').close()
assemble = {'plates': [{'plate_name': 'Milow', 'need_arrange': SEQ, 'objects': objs}]}
aj = f'{B}/proj/assemble_{printer}.json'
json.dump(assemble, open(aj, 'w'), indent=1)
fils = ';'.join(sorted(glob.glob(f'{B}/proj/fil_{printer}_*_{FARBE}.json' if FARBE and not MISCH else f'{B}/proj/fil_{printer}_*.json')))
print('Mischplatte' if MISCH else 'einfarbig', fils)
proc = f'{B}/proj/process_{printer}.json'
if SEQ:
    pj = json.load(open(proc)); pj['print_sequence'] = 'by object'; pj['enable_prime_tower'] = '0'
    proc = f'{B}/proj/process_{printer}_seq.json'; json.dump(pj, open(proc, 'w'), indent=1)
    print('Druckreihenfolge nach Objekt')
elif MISCH:   # Reinigungsturm des AMS fest rechts neben den Teilen (nicht auf Teilen, nicht in der Sperrzone vorn links)
    xmax = max(POS[on][0] + float(size[on][1][0]) for on in onames if on in ('Kater_Koerper', 'Kater_Kopf')); ymin = Y0
    pj = json.load(open(proc)); pj['wipe_tower_x'] = [str(round(xmax + GAP + 6, 1))]; pj['wipe_tower_y'] = [str(ymin + 60)]
    proc = f'{B}/proj/process_{printer}_misch.json'; json.dump(pj, open(proc, 'w'), indent=1)
    print('Reinigungsturm bei', pj['wipe_tower_x'], pj['wipe_tower_y'])
env = dict(os.environ, LD_LIBRARY_PATH=f'{B}/squashfs-root/bin:{B}/stubs', LC_ALL='C')
cmd = [f'{B}/squashfs-root/bin/bambu-studio', '--datadir', f'{B}/data', '--debug', '2',
       '--load-settings', f'{B}/proj/machine_{printer}.json;{proc}',
       '--load-filaments', fils, '--load-assemble-list', aj,
       '--slice', '0', '--outputdir', out, '--export-3mf', f'Milow_{printer}_roh.3mf']
r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=1800)
print('rc', r.returncode)
print('\n'.join(l for l in (r.stdout + r.stderr).splitlines() if 'error' in l.lower() or 'warn' in l.lower())[-3000:])
