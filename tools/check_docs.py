#!/usr/bin/env python3
"""Prüft die Doku gegen die Wirklichkeit: tote Links, Versionsangaben, Zugangsdaten, fremde Marken, unsichtbare Steuerzeichen.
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

# 2. Versionsnummer: CMakeLists = README-Abzeichen = README.de = oberster CHANGELOG-Eintrag
ver = re.search(r'PROJECT_VER\s+"([^"]+)"', open('CMakeLists.txt').read())
fw = ver.group(1) if ver else None
badge = [re.search(r'(?i)version-([0-9.]+)-', open(f).read()) for f in ('README.md', 'README.de.md')]
if not all(badge) or badge[0].group(1) != badge[1].group(1):
    err.append('Versions-Abzeichen in README.md und README.de.md fehlen oder weichen ab')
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
text = [f for f in files if re.search(r'\.(md|c|h|py|sh|mjs|js|html|json|txt|csv|yml|yaml|toml|ini|cfg|env)$|(^|/)\.env(\.[\w.-]+)?$', f)]
rules = [(r'(?i)(passw(or)?d|psk|secret|api[_-]?key)\s*[:=]\s*["\'][^"\'<>{}$]{6,}["\']', 'mögliches Passwort'),
         (r'BEGIN [A-Z ]*PRIVATE KEY', 'privater Schlüssel'),
         # Token-Präfixe der großen Anbieter (GitHub, GitLab, Anthropic, Slack, AWS)
         (r'\b(?:ghp|gho)_[A-Za-z0-9]{20,}|\bgithub_pat_[A-Za-z0-9_]{20,}|\bglpat-[A-Za-z0-9_-]{20,}'
          r'|\bsk-ant-[A-Za-z0-9_-]{20,}|\bxox[bp]-[A-Za-z0-9-]{10,}|\bAKIA[0-9A-Z]{16}\b', 'Zugangs-Token'),
         # ein echter Wert statt Platzhalter: "Bearer <token>", "Bearer {self.token}" und "Bearer ' + t" bleiben frei
         (r'\bBearer\s+[A-Za-z0-9._~+/=-]{20,}', 'Bearer-Token'),
         (r'(?i)token\s*[:=]\s*["\'][A-Za-z0-9]{20,}', 'mögliches Token'),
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
            shown = m.group(0)[:40] if what in ('private Heimnetz-Adresse', 'E-Mail-Adresse') else m.group(0)[:12] + '…'
            err.append(f'{what} in {f}: {shown}')   # Zugangsdaten nur angeschnitten: die Ausgabe landet im CI-Protokoll
for f in files:
    if f.endswith(('.png', '.svg', '.gif')) and re.search(r'(?i)sure.?pet|surepet', f):
        err.append(f'Bild mit Markennamen: {f}')

# 4b. keine unsichtbaren Steuerzeichen (Trojan Source): Bidi-Steuerung U+202A-202E, U+2066-2069; Nullbreite
#     U+200B-200D und U+FEFF (nur als BOM am Dateianfang erlaubt). In allen versionierten Textdateien.
hidden = re.compile('[\u202a-\u202e\u2066-\u2069\u200b-\u200d\ufeff]')
for f in files:
    try:
        s = open(f, encoding='utf-8').read()
    except (UnicodeDecodeError, OSError):   # Binärdatei oder im Arbeitsbaum gelöscht
        continue
    for m in hidden.finditer(s):
        if m.group() == '\ufeff' and m.start() == 0:
            continue
        err.append(f'unsichtbares Steuerzeichen U+{ord(m.group()):04X} in {f}, Zeile {s.count(chr(10), 0, m.start()) + 1}')

# 5. Richtwerte der App (seit 2.2.0 statt der Futterdatenbank): Katze/Hund, trocken/nass, plausibel
m = re.search(r"const GUIDE = \{ cat: \[\['Richtwert trocken', (\d+)\], \['Richtwert nass', (\d+)\]\], dog: \[\['Richtwert trocken', (\d+)\], \['Richtwert nass', (\d+)\]\] \}",
              open('web/index.html', encoding='utf-8').read())
if not m:
    err.append('web/index.html: Richtwerte (GUIDE) für Katze/Hund trocken/nass fehlen')
elif not (280 <= int(m[1]) <= 480 and 50 <= int(m[2]) <= 160 and 280 <= int(m[3]) <= 480 and 50 <= int(m[4]) <= 160):
    err.append(f'web/index.html: Richtwerte unplausibel {m.groups()}')

for e in err:
    print('FEHLER', e)
print(f'{len(md)} Markdown-Dateien, {len(text)} Textdateien geprüft, {len(err)} Fehler')
sys.exit(1 if err else 0)
