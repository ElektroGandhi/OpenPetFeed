# Legt das Augenbild des Firmware-Renderers in die Brille des Kater-Modells (Display-Lokalkoordinaten in mm).
# Aufruf (im Ordner generator/): python augen_im_gehaeuse.py <ppm-ordner von tools/eye_preview.c> <bild.png> <zustand> ...
import sys, numpy as np
sys.path.insert(0, '.')
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
import catsdf as C, render as R

TITLE = {'1_voll': 'beide Näpfe voll', '4_leer_rechts': 'rechts leer', '5_aufgeregt': 'Katze am Napf',
         '7_zufrieden': 'nach der Mahlzeit', '2_halb_links_voll_rechts': 'links halb voll'}

PX_PER_MM = 320 / 32.93          # aktive Fläche 32,93 x 17,75 mm
ACTIVE_SHIFT_MM = 1.25           # aktive Fläche liegt zum USB-C-Ende hin versetzt (hier: USB rechts, +u)

def ppm(p):
    d = open(p, 'rb').read(); h = d.split(b'\n', 3); w, hh = map(int, h[1].split())
    return np.frombuffer(h[3], np.uint8).reshape(hh, w, 3) / 255.0

def make_fn(img):
    orig = R.C.RGB['glass']
    def colorize(pp, col, inpocket):
        u, w, n = C.to_local_world(pp)
        x = np.round(160 + (u - ACTIVE_SHIFT_MM) * PX_PER_MM).astype(int)
        y = np.round(86 - w * PX_PER_MM).astype(int)
        ok = inpocket & (x >= 0) & (x < 320) & (y >= 0) & (y < 172)
        col[inpocket] = (0.02, 0.02, 0.03)            # Rand der Displayfront: schwarz
        col[ok] = img[y[ok], x[ok]]
        return col
    return colorize

src = open('render.py').read()
# Display-Einfärbung ersetzen: Augenbild statt Platzhalter
src = src.replace("    col[inpocket] = C.RGB['glass']", "    col = COLORIZE(pp, col, inpocket)")
a = src.index("    u_, w_, n_ = C.to_local_world(pp)"); b = src.index("    L1 = np.array")
src = src[:a] + src[b:]
src = src.split("if __name__ == '__main__':")[0]
G = {'__name__': 'r2', '__file__': __file__}
exec(src, G)
P = sys.argv[1]; out = sys.argv[2]
states = sys.argv[3:]
fig, axs = plt.subplots(1, len(states), figsize=(6 * len(states), 6))
for ax, s in zip(np.atleast_1d(axs), states):
    G['COLORIZE'] = make_fn(ppm(f'{P}/{s}.ppm'))
    ax.imshow(G['render'](0, 2, res=420, extent=34, center=(0, -14, 92))); ax.axis('off')
    ax.text(0.5, -0.03, TITLE.get(s, s), transform=ax.transAxes, ha='center', va='top', fontsize=20)
plt.tight_layout(pad=1.5); plt.savefig(out, dpi=60, bbox_inches='tight', pad_inches=0.25)
