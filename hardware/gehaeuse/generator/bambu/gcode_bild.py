"""Bild aus dem echten G-Code: jede gedruckte Außenfläche in der Farbe des gerade geladenen AMS-Filaments.
  python gcode_bild.py <plate_1.gcode> <bild.png> [Titel]
Zeigt, dass jede Farbfläche mit dem richtigen Filament gedruckt wird (vorne, hinten, oben). Die Bahnen werden alle
0,4 mm abgetastet; je Ansicht wird das Vorderste zuletzt gezeichnet."""
import sys, re, numpy as np
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
COL = np.array([[0x7A, 0x4A, 0x23], [0x16, 0x16, 0x16], [0xE8, 0xD3, 0xA8], [0xF4, 0xF4, 0xF2], [0xC8, 0x1E, 0x1E]]) / 255
g, out = sys.argv[1], sys.argv[2]
title = sys.argv[3] if len(sys.argv) > 3 else 'Echter G-Code: Farbe = gerade geladenes AMS-Filament'
seg = []; tool = 0; z = 0.0; feat = ''; x = y = 0.0; obj = False
rt = re.compile(r'^M620 S(\d+)A'); rx, ry, re_ = re.compile(r' X(-?[\d.]+)'), re.compile(r' Y(-?[\d.]+)'), re.compile(r' E(-?[\d.]+)')
SHOW = ('Outer wall', 'Overhang wall', 'Top surface', 'Bottom surface')
for line in open(g):
    m = rt.match(line)
    if m and int(m.group(1)) < 5: tool = int(m.group(1)); continue
    if line.startswith('; Z_HEIGHT:'): z = float(line.split(':')[1]); continue
    if line.startswith('; FEATURE:'): feat = line.split(':', 1)[1].strip(); continue
    if line.startswith('; start printing object'): obj = True; continue
    if line.startswith('; stop printing object'): obj = False; continue
    if not (line.startswith('G1 ') or line.startswith('G0 ')): continue
    x0, y0 = x, y
    m = rx.search(line); x = float(m.group(1)) if m else x
    m = ry.search(line); y = float(m.group(1)) if m else y
    e = re_.search(line)
    if obj and line.startswith('G1 ') and e and float(e.group(1)) > 0 and feat in SHOW and (x != x0 or y != y0):
        seg.append((x0, y0, x, y, z, tool))
S = np.array(seg)
L = np.hypot(S[:, 2] - S[:, 0], S[:, 3] - S[:, 1])
n = np.maximum(1, np.ceil(L / 0.4)).astype(int)
idx = np.repeat(np.arange(len(S)), n)
t = (np.arange(n.sum()) - np.repeat(np.cumsum(n) - n, n) + 0.5) / np.repeat(n, n)
P = np.c_[S[idx, 0] + (S[idx, 2] - S[idx, 0]) * t, S[idx, 1] + (S[idx, 3] - S[idx, 1]) * t, S[idx, 4], S[idx, 5]]
fig, axs = plt.subplots(1, 3, figsize=(21, 7), gridspec_kw={'width_ratios': [1, 1, 0.8]}, facecolor='white')
for ax, (ttl, sign, flip) in zip(axs[:2], (('Druckplatte von vorne', 1, False), ('Druckplatte von hinten', -1, True))):
    q = P[np.argsort(sign * -P[:, 1])]            # das Vorderste zuletzt
    ax.scatter(-q[:, 0] if flip else q[:, 0], q[:, 2], c=COL[q[:, 3].astype(int)], s=0.6, marker='s', linewidths=0, rasterized=True)
    ax.set_title(ttl); ax.set_aspect('equal'); ax.axis('off')
q = P[np.argsort(P[:, 2])]
axs[2].scatter(q[:, 0], q[:, 1], c=COL[q[:, 3].astype(int)], s=0.6, marker='s', linewidths=0, rasterized=True)
axs[2].set_title('Draufsicht'); axs[2].set_aspect('equal'); axs[2].axis('off')
for ax in axs: ax.set_facecolor('#d8dce4')
fig.suptitle(title); plt.tight_layout(); plt.savefig(out, dpi=75, facecolor='#d8dce4')
print('Bild:', out, len(P), 'Punkte aus', len(S), 'Bahnen')
