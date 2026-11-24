"""Nachbearbeitung des von Bambu Studio erzeugten Projekts: Stützen auf Objekt-Ebene (Kopf/Körper),
sprechende Namen; danach lädt Bambu Studio das Projekt erneut und slict es (Prüfung)."""
import sys, zipfile, re, os, subprocess, json
src, dst = sys.argv[1], sys.argv[2]
NAMES = {'assemble_1': 'Kater_Koerper', 'assemble_2': 'Kater_Kopf', 'assemble_3': 'Brille_Displaytraeger', 'assemble_4': 'USB_Einsatz'}
SUPPORT = {'assemble_1', 'assemble_2'}
# Körper: Stützen nur vom Druckbett aus (Hohlräume innen bleiben frei); Kopf: Sperre (Teil im Objekt)
BED_ONLY = {'assemble_1'}
STYPE = {'assemble_1': 'normal(auto)', 'assemble_2': 'tree(auto)'}   # wie make_project.py
zin = zipfile.ZipFile(src)
files = {n: zin.read(n) for n in zin.namelist()}
ms = files['Metadata/model_settings.config'].decode()
# Stütz-Metadaten auf Teil-Ebene entfernen
ms = re.sub(r'\s*<metadata key="(enable_support|support_type|support_threshold_angle)" value="[^"]*"/>', '', ms)
def fix_obj(m):
    block = m.group(0)
    nm = re.search(r'<metadata key="name" value="(assemble_\d)"/>', block)
    if not nm:
        return block
    a = nm.group(1)
    block = block.replace(f'<metadata key="name" value="{a}"/>', f'<metadata key="name" value="{NAMES[a]}"/>', 1)
    if a in SUPPORT:
        block = block.replace(f'<metadata key="name" value="{NAMES[a]}"/>',
                              f'<metadata key="name" value="{NAMES[a]}"/>\n    <metadata key="enable_support" value="1"/>\n'
                              f'    <metadata key="support_type" value="{STYPE[a]}"/>\n    <metadata key="support_threshold_angle" value="35"/>\n    <metadata key="flush_into_infill" value="1"/>\n    <metadata key="flush_into_support" value="1"/>'
                              + ('\n    <metadata key="support_on_build_plate_only" value="1"/>' if a in BED_ONLY else ''), 1)
    if a in ('assemble_1', 'assemble_2'):
        # Kopf/Körper: Objekt-Filament = Schwarz (2). Bambu Studio druckt die Füllung mit dem Objekt-Filament - der Kern
        # ist schwarz, sonst ginge das meiste Material in Karamell (Platz 1). Die Farbteile behalten ihr Filament.
        i = block.find('<part')
        head, tail = (block[:i], block[i:]) if i >= 0 else (block, '')
        head = re.sub(r'\s*<metadata key="extruder" value="\d+"/>', '', head)
        head = head.replace(f'<metadata key="name" value="{NAMES[a]}"/>', f'<metadata key="name" value="{NAMES[a]}"/>\n    <metadata key="extruder" value="2"/>', 1)
        block = head + tail
    if a in ('assemble_3', 'assemble_4'):        # Brille und USB-Klappe (Rückenfarbe): ganzes Objekt schwarz (Filament 2)
        block = re.sub(r'<metadata key="extruder" value="\d+"/>', '<metadata key="extruder" value="2"/>', block)
        block = block.replace(f'<metadata key="name" value="{NAMES[a]}"/>', f'<metadata key="name" value="{NAMES[a]}"/>\n    <metadata key="extruder" value="2"/>', 1)
    return block
ms = re.sub(r'<object id="\d+">.*?</object>', fix_obj, ms, flags=re.S)
ms = re.sub(r'(value="(?:Kater|Brille|USB)[^"]*?)_1"', r'\1"', ms)                    # "_1"-Suffix weg
ms = re.sub(r'value="(Kater_Koerper|Kater_Kopf|Brille_Displaytraeger|USB_Einsatz)__', 'value="', ms)
files['Metadata/model_settings.config'] = ms.encode()
# alte Slice-Ergebnisse entfernen (werden neu erzeugt)
for n in list(files):
    if n.startswith('Metadata/plate_1.gcode') or n in ('Metadata/plate_1.json', 'Metadata/slice_info.config'):
        files.pop(n)
with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED) as z:
    for n, b in files.items():
        z.writestr(n, b)
print('geschrieben', dst)
