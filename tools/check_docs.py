#!/usr/bin/env python3
"""Prüft die Doku gegen die Wirklichkeit: tote Links, Versionsangaben, Zugangsdaten, fremde Marken.
Aufruf: python3 tools/check_docs.py   (Rückgabewert 1 bei Fehlern)"""
import os, re, subprocess, sys

root = os.path.normpath(os.path.join(os.path.dirname(__file__), '..'))
os.chdir(root)
files = subprocess.run(['git', 'ls-files'], capture_output=True, text=True, check=True).stdout.split('\n')
files = [f for f in files if f and not f.startswith('managed_components/')]
md = [f for f in files if f.endswith('.md')]
err = []

# 1. relative Links und <img>-Bilder in Markdown zeigen auf vorhandene Dateien
for f in md:
    for m in re.finditer(r'(?:\]\(|<img [^>]*src=")([^)"#\s]+)', open(f, encoding='utf-8').read()):
        t = m.group(1)
        if t.startswith(('http', 'mailto')):
            continue
        if not os.path.exists(os.path.normpath(os.path.join(os.path.dirname(f), t))):
            err.append(f'toter Link in {f}: {t}')

# 2. Versionsnummer: CMakeLists = README-Abzeichen = README.en = oberster CHANGELOG-Eintrag
ver = re.search(r'PROJECT_VER\s+"([^"]+)"', open('CMakeLists.txt').read())
fw = ver.group(1) if ver else None
badge = [re.search(r'(?i)version-([0-9.]+)-', open(f).read()) for f in ('README.md', 'README.en.md')]
if not all(badge) or badge[0].group(1) != badge[1].group(1):
    err.append('Versions-Abzeichen in README.md und README.en.md fehlen oder weichen ab')
top = re.search(r'^## \[?v?([0-9]+\.[0-9]+\.[0-9]+)', open('CHANGELOG.md', encoding='utf-8').read(), re.M)
if badge[0] and top and badge[0].group(1) != top.group(1):
    err.append(f'README zeigt {badge[0].group(1)}, CHANGELOG beginnt mit {top.group(1)}')
if fw and not os.path.exists(f'firmware/opencatfeed-{fw}-komplett.bin'):
    err.append(f'Firmware {fw} (CMakeLists) hat keine firmware/opencatfeed-{fw}-komplett.bin')

# 3. Prüfsummen der Release-Firmware stimmen
if os.path.exists('firmware/SHA256SUMS'):
    r = subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd='firmware', capture_output=True, text=True)
    if r.returncode:
        err.append('firmware/SHA256SUMS stimmt nicht:\n' + r.stdout[-400:])

# 4. keine Zugangsdaten, privaten Adressen oder Fremdmarken in versionierten Textdateien
text = [f for f in files if re.search(r'\.(md|c|h|py|sh|mjs|js|html|json|txt|csv|yml|yaml)$', f)]
rules = [(r'(?i)(passw(or)?d|psk|secret|api[_-]?key)\s*[:=]\s*["\'][^"\'<>{}$]{6,}["\']', 'mögliches Passwort'),
         (r'BEGIN [A-Z ]*PRIVATE KEY', 'privater Schlüssel'),
         (r'192\.168\.(?!4\.1\b)\d+\.\d+', 'private Heimnetz-Adresse'),
         (r'[\w.+-]+@(?!users\.noreply)[\w-]+\.(com|de|net|org)\b', 'E-Mail-Adresse')]
ok_mail = ('noreply', 'example')
for f in text:
    if f.startswith(('tools/webtest/node_modules', 'web/vendor')) or f.endswith('package-lock.json') or f == 'tools/check_docs.py' or f.startswith('tools/display_sim/'):  # Simulator: Testadressen
        continue
    try:
        s = open(f, encoding='utf-8').read()
    except UnicodeDecodeError:
        continue
    for rx, what in rules:
        for m in re.finditer(rx, s):
            if what == 'E-Mail-Adresse' and any(k in m.group(0) for k in ok_mail):
                continue
            err.append(f'{what} in {f}: {m.group(0)[:40]}')
for f in files:
    if f.endswith(('.png', '.svg', '.gif')) and re.search(r'(?i)sure.?pet|surepet', f):
        err.append(f'Bild mit Markennamen: {f}')

# 5. Futterdatenbank: Quelle und Lizenz genannt, jeder Eintrag plausibel (wie tools/futter/futter_bauen.py)
import json
try:
    db = json.load(open('web/futter.json', encoding='utf-8'))
    if 'ODbL' not in db.get('lizenz', '') or 'Open Pet Food Facts' not in db.get('quelle', ''):
        err.append('web/futter.json: Quelle/Lizenz (Open Pet Food Facts, ODbL) fehlt')
    rng = {'trocken': (280, 480), 'nass': (50, 160), 'snack': (150, 480)}
    for f in db.get('futter', []):
        lo, hi = rng.get(f.get('t'), (0, -1))
        if f.get('a') not in ('katze', 'hund') or not lo <= f.get('k', 0) <= hi or not f.get('n'):
            err.append(f'web/futter.json: unplausibler Eintrag {f}')
    arten = {(f['a'], f['t']) for f in db.get('futter', []) if f.get('s') == 'richtwert'}
    if not {('katze', 'trocken'), ('katze', 'nass'), ('hund', 'trocken'), ('hund', 'nass')} <= arten:
        err.append('web/futter.json: Richtwerte für Katze/Hund trocken/nass fehlen')
except (OSError, ValueError) as e:
    err.append(f'web/futter.json nicht lesbar: {e}')

for e in err:
    print('FEHLER', e)
print(f'{len(md)} Markdown-Dateien, {len(text)} Textdateien geprüft, {len(err)} Fehler')
sys.exit(1 if err else 0)
