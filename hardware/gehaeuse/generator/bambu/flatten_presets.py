"""Löst die Vererbung der Bambu-Systemprofile auf (die Bambu-Studio-CLI tut das nicht selbst) und schreibt
vollständige Drucker-, Prozess- und Filament-Presets nach $BAMBU_WORK/proj/.
Ohne diesen Schritt fehlen u. a. die AMS-Wechselbefehle (M620/T) im G-Code!
Aufruf: python3 flatten_presets.py   (BAMBU_WORK zeigt auf den Ordner mit squashfs-root/)"""
import glob, json, os

B = os.environ.get('BAMBU_WORK', os.path.expanduser('~/bambu-work'))
R = f'{B}/squashfs-root/resources/profiles/BBL'
os.makedirs(f'{B}/proj', exist_ok=True)

def index(sub):
    d = {}
    for f in glob.glob(f'{R}/{sub}/**/*.json', recursive=True):
        try:
            j = json.load(open(f))
        except Exception:
            continue
        if 'name' in j:
            d[j['name']] = j
    return d

def flat(idx, name):
    j = idx[name]
    base = flat(idx, j['inherits']) if j.get('inherits') else {}
    out = dict(base)
    out.update(j)
    return out

def templates(sub, name, j):
    # "<Name> template <schlüssel>.json" enthält modellspezifischen G-Code (Start, Filamentwechsel, ...)
    for f in glob.glob(f'{R}/{sub}/{glob.escape(name)} template *.json'):
        t = json.load(open(f))
        key = os.path.basename(f)[len(name) + 10:-5]
        if key in t:
            j[key] = t[key]

M, P, F = index('machine'), index('process'), index('filament')
PRINTERS = {
    'X1C': ('Bambu Lab X1 Carbon 0.4 nozzle', '0.20mm Standard @BBL X1C', 'Bambu PLA Basic @BBL X1C'),
    'P1S': ('Bambu Lab P1S 0.4 nozzle', '0.20mm Standard @BBL X1C', 'Bambu PLA Basic @BBL P1S 0.4 nozzle'),
    'A1': ('Bambu Lab A1 0.4 nozzle', '0.20mm Standard @BBL A1', 'Bambu PLA Basic @BBL A1'),
}
COLORS = [('braun', '#7D6556'), ('schwarz', '#000000'), ('weiss', '#FFFFFF'), ('beige', '#F7E6DE')]   # Bambu PLA Matte Dark Brown, Matte Charcoal, Matte Ivory White, Basic Beige
for key, (mach, proc, fil) in PRINTERS.items():
    m = flat(M, mach); m.pop('inherits', None); m.update(name=mach, **{'from': 'system'}); templates('machine', mach, m)
    p = flat(P, proc); p.pop('inherits', None); p.update(name=proc, **{'from': 'system'})
    json.dump(m, open(f'{B}/proj/machine_{key}.json', 'w'), indent=1)
    json.dump(p, open(f'{B}/proj/process_{key}.json', 'w'), indent=1)
    full = flat(F, fil)
    for old in glob.glob(f'{B}/proj/fil_{key}_*.json'):   # Profile eines früheren Farbschemas nicht mitladen
        os.remove(old)
    for i, (n, c) in enumerate(COLORS):
        j = dict(full)
        j.update({'name': f'PLA {n} (Milow) @{key}', 'from': 'system', 'instantiation': 'true',
                  'filament_colour': [c], 'inherits': fil})
        json.dump(j, open(f'{B}/proj/fil_{key}_{i + 1}_{n}.json', 'w'), indent=1)
    print(key, 'ok:', len(m), 'Druckerwerte, change_filament_gcode', len(m.get('change_filament_gcode', '')), 'Zeichen')
