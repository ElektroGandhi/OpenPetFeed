"""Lässt Bambu Studio (CLI) selbst ein natives Projekt bauen: STL-Teile -> Objekte mit Filament je Teil,
farbige Filament-Presets, Drucker+Prozess, slicen, als Projekt-3MF exportieren."""
import json, os, subprocess, sys, glob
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
SLOT = {'dunkelbraun': 1, 'schwarz': 2, 'karamell': 3, 'weiss': 4, 'beige': 5}
OBJ = {'Kater_Koerper': 1, 'Kater_Kopf': 2, 'Brille_Displaytraeger': 3, 'USB_Einsatz': 4}
# Körper: klassische Stützen (wachsen senkrecht vom Druckbett, können nicht durch den USB-Tunnel in den Körper
# abbiegen); Kopf: Baumstützen außen, alle Innenräume gesperrt
SUPPORT_TYPE = {'Kater_Koerper': 'normal(auto)', 'Kater_Kopf': 'tree(auto)'}
objs = []
for f in sorted(glob.glob(f'{STL}/*.stl')):
    oname, pname = os.path.basename(f)[:-4].split('__')
    color = pname.split('_')[-1]
    o = {'path': f, 'count': 1, 'filaments': [SLOT[color]], 'assemble_index': [OBJ[oname]],
         'pos_x': [0.0], 'pos_y': [0.0], 'pos_z': [0.0]}
    if oname in ('Kater_Kopf', 'Kater_Koerper'):
        o['print_params'] = {'enable_support': '1', 'support_type': SUPPORT_TYPE[oname], 'support_threshold_angle': '35'}
    objs.append(o)
# Stützensperren als Teil des jeweiligen Objekts: keine Stützen in geschlossenen Hohlräumen
# (Teiltyp-Namen wie in Bambu-3MF: normal_part, modifier_part, negative_part, support_blocker, support_enforcer -
#  ein unbekannter Name wird stillschweigend zum normalen, gedruckten Teil!)
for f in sorted(glob.glob(f'{BLOCK}/*__*.stl')) if BLOCK else []:
    oname = os.path.basename(f)[:-4].split('__')[0]
    objs.append({'path': f, 'count': 1, 'filaments': [1], 'assemble_index': [OBJ[oname]], 'subtype': 'support_blocker',
                 'pos_x': [0.0], 'pos_y': [0.0], 'pos_z': [0.0]})
assemble = {'plates': [{'plate_name': 'Milow', 'need_arrange': True, 'objects': objs}]}
aj = f'{B}/proj/assemble_{printer}.json'
json.dump(assemble, open(aj, 'w'), indent=1)
fils = ';'.join(sorted(glob.glob(f'{B}/proj/fil_{printer}_*.json')))
env = dict(os.environ, LD_LIBRARY_PATH=f'{B}/squashfs-root/bin:{B}/stubs', LC_ALL='C')
os.makedirs(out, exist_ok=True)
cmd = [f'{B}/squashfs-root/bin/bambu-studio', '--datadir', f'{B}/data', '--debug', '2',
       '--load-settings', f'{B}/proj/machine_{printer}.json;{B}/proj/process_{printer}.json',
       '--load-filaments', fils, '--load-assemble-list', aj,
       '--slice', '0', '--outputdir', out, '--export-3mf', f'Milow_{printer}_roh.3mf']
r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=1800)
print('rc', r.returncode)
print('\n'.join(l for l in (r.stdout + r.stderr).splitlines() if 'error' in l.lower() or 'warn' in l.lower())[-3000:])
