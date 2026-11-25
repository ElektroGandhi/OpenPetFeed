"""Wandstärken prüfen (nach build3.py): python wall_check.py parts3.pkl
Schnitte quer zur jeweiligen Achse; gemessen wird der kleinste Abstand zwischen dem Loch und der
nächsten anderen Kante im Schnitt (= dünnste Stelle der Wand):
  - Kopf rund um den Steckschacht der Brille (Schnitte senkrecht zur Brillenachse)
  - Kopf rund um die Halsbuchse, Körper-Zapfen rund um den Kabelkanal (waagrechte Schnitte)
Ziel: >= 1,6 mm (4 Linien à 0,4 mm), federnde Zapfensegmente >= 1,2 mm."""
import sys, pickle, numpy as np
from manifold3d import Manifold, Mesh

P = pickle.load(open(sys.argv[1], 'rb'))
mani = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
ok = True

def inside(lp, x, y):
    xs, ys = lp[:, 0], lp[:, 1]
    xr, yr = np.roll(xs, 1), np.roll(ys, 1)
    return np.sum(((ys > y) != (yr > y)) & (x < (xr - xs) * (y - ys) / (yr - ys + 1e-12) + xs)) % 2 == 1

def dense(lp, step=0.1):
    out = []
    for a, b in zip(lp, np.roll(lp, -1, 0)):
        k = max(1, int(np.ceil(np.linalg.norm(b - a) / step)))
        out.append(a + (b - a) * np.arange(k)[:, None] / k)
    return np.vstack(out)

def area(lp):
    return 0.5 * float(np.sum(lp[:, 0] * np.roll(lp[:, 1], -1) - np.roll(lp[:, 0], -1) * lp[:, 1]))

def mindist(a, b):
    a = a if len(a) > 2 and np.max(np.linalg.norm(np.diff(a, axis=0), axis=1)) <= 0.11 else dense(a)
    b, best = dense(b), np.inf
    for i in range(0, len(a), 400):   # chunks: keep the distance matrix small
        d = np.hypot(a[i:i + 400, None, 0] - b[None, :, 0], a[i:i + 400, None, 1] - b[None, :, 1])
        best = min(best, float(d.min()))
    return best

def walls(m, z, keep=None, min_hole=1.0):
    """slice at height z: (thinnest outer wall = hole to outer boundary, thinnest web between two holes);
    keep(points) -> mask: only these parts of the hole boundaries count"""
    loops = [np.asarray(p) for p in m.slice(z).to_polygons()]
    outer = [lp for lp in loops if area(lp) > 0]
    holes = [lp for lp in loops if area(lp) < 0 and abs(area(lp)) > min_hole]   # ignore slivers at feature ends
    if not holes or not outer: return None, None
    if keep is not None:
        holes = [d[keep(d)] for d in (dense(h) for h in holes)]
        holes = [h for h in holes if len(h)]
        if not holes: return None, None
    wall = min(mindist(h, o) for h in holes for o in outer)
    web = min((mindist(a, b) for i, a in enumerate(holes) for b in holes[i + 1:]), default=np.inf)
    return wall, web

# 1) head around the glasses shaft and the Dupont cavity behind it (head in the glasses frame X=u, Y=w, Z=n)
L4 = np.vstack([P['loc2world'], [0, 0, 0, 1]])
head_local = mani(P['head_all']).transform(np.linalg.inv(L4)[:3])
hw, hh, r, n0, n1 = P['shaft']
n_plate = P['plate_n']   # in front of it the frame recess: its rim carries nothing
# only the shaft and the cavity count here (w > -13); where the cable channel leaves the cavity
# downwards and enters the neck socket is checked in part 2
# Stiftbohrungen der Steckteile (< 30 mm² im Schnitt) zählen hier nicht: sie münden schräg in ihre Tasche
res = [(n, *walls(head_local, n, lambda q: q[:, 1] > -13.0, 30.0)) for n in np.arange(n_plate + 0.3, n1 + 21.5, 0.5) + 0.05]
res = [x for x in res if x[1] is not None]
print('Kopf, Wand um Brillenschacht und Stecker-Hohlraum (je 0,5 mm tiefer):')
print('   ', ', '.join(f'{w:.1f}' for _, w, _ in res), 'mm')
wmin = min(res, key=lambda x: x[1])
print(f'    dünnste Stelle {wmin[1]:.2f} mm bei n = {wmin[0]:.1f} mm')
ok &= wmin[1] >= 1.6

# 2) neck
zc = P['z_cut']; pc = P['peg_center']
head_m = mani(P['head_all'])
ws = [walls(head_m, z) for z in np.arange(zc + 0.55, zc + P['socket'][2], 1.0)]
ws = [x for x in ws if x[0] is not None]
print('Kopf um die Halsbuchse, Außenwand (je 1 mm höher):', ', '.join(f'{w:.2f}' for w, _ in ws), 'mm')
print('    Steg zwischen Buchse und Nockentaschen:', f'{min(x[1] for x in ws):.2f} mm (nur Führung)')
ok &= min(w for w, _ in ws) >= 1.6
B, T, chr_ = P['channel']
def axis_xy(z):
    t = (z - B[2]) / (T[2] - B[2]); return B[:2] + t * (T[:2] - B[:2])
# peg: four sprung segments (the slots open the ring) -> radial wall between channel and peg surface,
# from the geometry: peg radius minus distance of the channel wall from the peg centre
pa, pb = P['peg_ab']
wp = []
for z in np.arange(zc + 0.2, zc + 7.5, 0.5):
    a = axis_xy(z)
    th = np.linspace(0, 2 * np.pi, 360, endpoint=False)
    q = a[None, :] + chr_ * np.stack([np.cos(th), np.sin(th)], 1) - pc[None, :2]   # channel wall rel. to peg centre
    ang = np.arctan2(q[:, 1], q[:, 0])
    R = 1 / np.sqrt((np.cos(ang) / pa) ** 2 + (np.sin(ang) / pb) ** 2)            # peg (ellipse) radius there
    wp.append(float(np.min(R - np.hypot(q[:, 0], q[:, 1]))))
print('Zapfen um den Kabelkanal (je 0,5 mm höher):', ', '.join(f'{w:.2f}' for w in wp), 'mm')
ok &= min(wp) >= 1.2
print('Ergebnis:', 'ok' if ok else 'zu dünn')
sys.exit(0 if ok else 1)
