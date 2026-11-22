"""Übersichtsbild der Augen-Zustände aus den PPM-Dateien von tools/eye_preview.c:
   gcc -O2 -Imain tools/eye_preview.c main/eye_draw.c -o /tmp/ep && /tmp/ep /tmp/augen
   python3 tools/eye_sheet.py /tmp/augen docs/augen/zustaende.png        (braucht numpy, matplotlib)"""
import sys, glob, os, numpy as np
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt

TITLE = {'1_voll': 'beide Näpfe voll', '2_halb_links_voll_rechts': 'links halb, rechts voll', '3_fast_leer': 'fast leer (15 % / 35 %)',
         '4_leer_rechts': 'rechts leer: Lid zu', '4b_beide_leer': 'beide leer', '5_aufgeregt': 'Katze am Napf: aufgeregt',
         '6_solidaritaet': 'Nassfutter rechts leer: macht links nach', '7_zufrieden': 'nach der Mahlzeit: zufrieden', '8_blinzeln': 'Blinzeln'}
def ppm(p):
    d = open(p, 'rb').read(); h = d.split(b'\n', 3); w, hh = map(int, h[1].split())
    return np.frombuffer(h[3], np.uint8).reshape(hh, w, 3)
files = sorted(glob.glob(os.path.join(sys.argv[1], '*.ppm')))
cols, rows = 3, (len(files) + 2) // 3
fig, axs = plt.subplots(rows, cols, figsize=(cols * 4.2, rows * 2.6), facecolor='#202020')
for ax in axs.ravel(): ax.axis('off')
for ax, f in zip(axs.ravel(), files):
    k = os.path.basename(f)[:-4]
    ax.imshow(ppm(f)); ax.set_title(TITLE.get(k, k), color='#eeeeee', fontsize=11)
plt.tight_layout(); plt.savefig(sys.argv[2], dpi=80, facecolor='#202020')
