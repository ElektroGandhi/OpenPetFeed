"""Schnelle Farbvorschau des Katers aus dem SDF-Modell (ohne Meshing): vorne, Seite, hinten, schräg oben.
   python streifen_vorschau.py <bild.png> [auflösung]"""
import sys, time, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
import render as R
out = sys.argv[1]; res = int(sys.argv[2]) if len(sys.argv) > 2 else 300
views = [(0, 8, 'vorne'), (90, 6, 'rechts'), (180, 8, 'hinten'), (215, 40, 'hinten schräg oben'), (270, 6, 'links')]
t0 = time.time()
fig, axs = plt.subplots(1, len(views), figsize=(4.2 * len(views), 4.6))
for ax, (az, el, name) in zip(axs, views):
    ax.imshow(R.render(az, el, res=res)); ax.set_title(name, fontsize=13); ax.axis('off')
plt.tight_layout(); plt.savefig(out, dpi=70)
print(f'{out} ({time.time() - t0:.0f} s)')
