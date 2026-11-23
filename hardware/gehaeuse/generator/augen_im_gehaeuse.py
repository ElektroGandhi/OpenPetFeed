# Legt das Augenbild des Firmware-Renderers in die Brille des Kater-Modells (Display-Lokalkoordinaten in mm).
# Aufruf (im Ordner generator/): python augen_im_gehaeuse.py <ppm-ordner von tools/eye_preview.c> <bild.png> <zustand> ...
# Als Modul: render_mit_augen(ppm, az, el, res, extent, center) -> RGB-Bild (für titelbild.py)
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
import catsdf as C, render as R

PX_PER_MM = 320 / 32.93          # aktive Fläche 32,93 x 17,75 mm
ACTIVE_SHIFT_MM = 1.25           # aktive Fläche liegt zum USB-C-Ende hin versetzt (hier: USB rechts, +u)
TITLE = {'1_voll': 'beide Näpfe voll', '4_leer_rechts': 'rechts leer', '5_aufgeregt': 'Katze am Napf',
         '7_zufrieden': 'nach der Mahlzeit', '2_halb_links_voll_rechts': 'links halb voll'}

def ppm(p):
    d = open(p, 'rb').read(); h = d.split(b'\n', 3); w, hh = map(int, h[1].split())
    return np.frombuffer(h[3], np.uint8).reshape(hh, w, 3) / 255.0

def _make_fn(img):
    def colorize(pp, col, inpocket):
        u, w, n = C.to_local_world(pp)
        x = np.round(160 + (u - ACTIVE_SHIFT_MM) * PX_PER_MM).astype(int)
        y = np.round(86 - w * PX_PER_MM).astype(int)
        ok = inpocket & (x >= 0) & (x < 320) & (y >= 0) & (y < 172)
        col[inpocket] = (0.02, 0.02, 0.03)            # Rand der Displayfront: schwarz
        col[ok] = img[y[ok], x[ok]]
        return col
    return colorize

_src = open(R.__file__).read()
_src = _src.replace("    col[inpocket] = C.RGB['glass']", "    col = COLORIZE(pp, col, inpocket)")
_a = _src.index("    u_, w_, n_ = C.to_local_world(pp)"); _b = _src.index("    L1 = np.array")
_src = _src[:_a] + _src[_b:]
_src = _src.split("if __name__ == '__main__':")[0]
_G = {'__name__': 'r2', '__file__': R.__file__}
exec(_src, _G)

def render_mit_augen(ppm_path, az=0, el=2, res=420, extent=34, center=(0, -14, 92)):
    _G['COLORIZE'] = _make_fn(ppm(ppm_path))
    return _G['render'](az, el, res=res, extent=extent, center=center)

if __name__ == '__main__':
    P = sys.argv[1]; out = sys.argv[2]
    states = sys.argv[3:]
    fig, axs = plt.subplots(1, len(states), figsize=(6 * len(states), 6))
    for ax, s in zip(np.atleast_1d(axs), states):
        ax.imshow(render_mit_augen(f'{P}/{s}.ppm')); ax.axis('off')
        ax.text(0.5, -0.03, TITLE.get(s, s), transform=ax.transAxes, ha='center', va='top', fontsize=20)
    plt.tight_layout(pad=1.5); plt.savefig(out, dpi=60, bbox_inches='tight', pad_inches=0.25)
