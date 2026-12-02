"""Nachbearbeitung des von Bambu Studio erzeugten Projekts: Stützen auf Objekt-Ebene, sprechende Namen, alle Objekte
mit Filament 1 (eine Druckplatte = eine Farbe); danach lädt Bambu Studio das Projekt erneut und slict es (Prüfung).
Die Zuordnung assemble_N -> Objektname schreibt make_project.py als names.json neben das Rohprojekt."""
import sys, zipfile, re, os, json
src, dst = sys.argv[1], sys.argv[2]
NAMES = json.load(open(os.path.join(os.path.dirname(src), 'names.json')))
MISCH = os.path.exists(os.path.join(os.path.dirname(src), 'misch'))   # make_project.py legt die Marke an
OHNE_STUETZEN = {'Brille_Displaytraeger', 'USB_Halbschale_L', 'USB_Halbschale_R'}         # liegen flach, brauchen keine
# Körper: klassische Stützen nur vom Druckbett (Hohlräume innen bleiben frei); alles andere: Baumstützen
STYPE = {n: ('normal(auto)' if n == 'Kater_Koerper' else 'tree(auto)') for n in NAMES.values()}
BED_ONLY = {'Kater_Koerper'}
zin = zipfile.ZipFile(src)
files = {n: zin.read(n) for n in zin.namelist()}
ms = files['Metadata/model_settings.config'].decode()
# Stütz-Metadaten auf Teil-Ebene entfernen
ms = re.sub(r'\s*<metadata key="(enable_support|support_type|support_threshold_angle)" value="[^"]*"/>', '', ms)


def fix_obj(m):
    block = m.group(0)
    nm = re.search(r'<metadata key="name" value="(assemble_\d+)"/>', block)
    if not nm:
        return block
    a = nm.group(1); name = NAMES[a]
    block = block.replace(f'<metadata key="name" value="{a}"/>', f'<metadata key="name" value="{name}"/>', 1)
    # Objekt mit Filament 1; die Teile behalten ihren Slot (Mischplatte: gedruckte Farben unten), sonst ebenfalls 1
    i = block.find('<part'); i = len(block) if i < 0 else i
    head, parts = block[:i], block[i:]
    alt = re.search(r'<metadata key="extruder" value="(\d+)"/>', head)
    head = re.sub(r'\s*<metadata key="extruder" value="\d+"/>', '', head)
    # Mischplatte: ein Objekt aus nur einem Teil trägt seinen Slot nur auf Objekt-Ebene (z. B. beige Innenohren)
    # (der Slicer nimmt bei einteiligen Objekten den Objekt-Slot, nicht den des Teils)
    teil_slots = re.findall(r'<metadata key="extruder" value="(\d+)"/>', parts)
    slot = '1'
    if MISCH and parts.count('subtype="normal_part"') == 1:
        slot = teil_slots[0] if teil_slots else (alt.group(1) if alt else '1')
    if not MISCH: parts = re.sub(r'(<metadata key="extruder" value=")\d+("/>)', r'\g<1>1\2', parts)
    block = head + parts
    extra = f'\n    <metadata key="extruder" value="{slot}"/>'
    if name not in OHNE_STUETZEN:
        extra += (f'\n    <metadata key="enable_support" value="1"/>\n    <metadata key="support_type" value="{STYPE[name]}"/>'
                  '\n    <metadata key="support_threshold_angle" value="35"/>'
                  + ('\n    <metadata key="support_on_build_plate_only" value="1"/>' if name in BED_ONLY else ''))
    return block.replace(f'<metadata key="name" value="{name}"/>', f'<metadata key="name" value="{name}"/>' + extra, 1)


ms = re.sub(r'<object id="\d+">.*?</object>', fix_obj, ms, flags=re.S)
for name in NAMES.values():                                                          # Teilnamen aufräumen
    ms = ms.replace(f'value="{name}__', 'value="')
    ms = re.sub(rf'(value="{re.escape(name)}[^"]*?)_1"', r'\1"', ms)
files['Metadata/model_settings.config'] = ms.encode()
# alte Slice-Ergebnisse entfernen (werden neu erzeugt)
for n in list(files):
    if n.startswith('Metadata/plate_1.gcode') or n in ('Metadata/plate_1.json', 'Metadata/slice_info.config'):
        files.pop(n)
with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
    for n, b in files.items():
        z.writestr(n, b)
print('geschrieben', dst)
