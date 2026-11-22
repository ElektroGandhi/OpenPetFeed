"""Einsteck-Simulation aller Rastverbindungen + Dehnungsnachweis der Federelemente (PLA)."""
import sys, pickle, numpy as np
from manifold3d import Manifold, Mesh
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
d = pickle.load(open(sys.argv[1], 'rb'))
mk = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
H = Manifold(); Bd = Manifold()
for vf in d['head'].values(): H = H + mk(vf)
for vf in d['body'].values(): Bd = Bd + mk(vf)
G = mk(d['glasses']).transform(d['loc2world'])
CR = mk(d['cradle']).transform(d['cr2world'])
L2W, C2W = d['loc2world'], d['cr2world']

def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])
# Micro-USB-Platine 13.5 x 16 x 1.6 mit Buchse (7.5 x 5.5 x 2.8, 0.6 mm Überstand), in Kassetten-Koordinaten
FP_T, REC_OVH, ZP = 1.6, 0.6, 2.2   # wie build3.py
pcb_c = box(-6.75, 6.75, FP_T + REC_OVH, FP_T + REC_OVH + 16.0, ZP, ZP + 1.6) + box(-3.75, 3.75, FP_T, FP_T + 5.5, ZP + 1.6, ZP + 1.6 + 2.8)
cr_c = mk(d['cradle'])

def sweep(name, moving, fixed, direction, s_max, step=0.25):
    direction = np.asarray(direction, float); direction /= np.linalg.norm(direction)
    S = np.arange(s_max, -1e-9, -step); V = []; where = []
    for s in S:
        inter = moving.translate((direction * s).tolist()) ^ fixed
        v = inter.volume(); V.append(v)
        where.append(inter.bounding_box() if v > 1e-6 else None)
    V = np.array(V)
    contact = S[V > 1e-6]
    print(f'\n== {name} ==')
    print(f'  Endlage (s=0): Überschneidung {V[-1]:.3f} mm3  -> {"sitzt spannungsfrei" if V[-1] < 1e-3 else "VORSPANNUNG"}')
    if len(contact):
        i = int(np.argmax(V))
        bb = where[i]
        print(f'  Rastkontakt zwischen s = {contact.min():.2f} … {contact.max():.2f} mm, max. {V.max():.2f} mm3 bei s = {S[i]:.2f}')
        print(f'  Ort des Kontakts (Bounding-Box): x {bb[0]:.1f}…{bb[3]:.1f}, y {bb[1]:.1f}…{bb[4]:.1f}, z {bb[2]:.1f}…{bb[5]:.1f}')
    else:
        print('  kein Kontakt auf dem Weg')
    return S, V

res = {}
dirG = L2W[:, 2] / np.linalg.norm(L2W[:, 2])                      # lokale n-Achse (in den Kopf) in Weltkoordinaten
res['Brille → Kopf'] = sweep('Brille → Kopf (Schnapp-Zungen)', G, H, -dirG, 16)
res['Kopf → Körper'] = sweep('Kopf → Körper (Schnapp-Zapfen + Nocken)', H, Bd, [0, 0, 1], 14)
dirC = C2W[:, 1] / np.linalg.norm(C2W[:, 1])                      # Kassetten-Y (nach innen) in Welt
res['USB-Einsatz → Körper'] = sweep('USB-Einsatz → Körper (Schnapphaken)', CR, Bd, -dirC, 16)
res['Platine → USB-Einsatz'] = sweep('Micro-USB-Platine → USB-Einsatz (Schienen + Rastnasen)', pcb_c, cr_c, [0, 1, 0], 18)

# Dehnungsnachweis (Biegebalken, eps = 1.5 * t * y / L^2), zulässig für PLA-Schnappverbindungen ca. 2 %
print('\n== Dehnung der Federelemente (zulässig PLA ≈ 2 %) ==')
# t = Dicke an der Wurzel, Auslenkung = Rastüberdeckung, L = Wurzel bis Rastnase (Werte aus build3.py)
rows = [('Brillen-Zunge', 1.2, 0.30, 14.1 - 4.5 - 2.6),
        ('Halszapfen-Segment', 3.4, 0.20, 9.0 - 1.0),
        ('USB-Schnapphaken', 0.9, 0.60, 10.65),
        ('Platinen-Schiene (Rastnase)', 2.0, 0.35, 18.35 - 6.6)]
for n, t, y, L in rows:
    eps = 1.5 * t * y / L ** 2 * 100
    print(f'  {n:28s} t={t:.1f} mm  Auslenkung={y:.2f} mm  L={L:.1f} mm  ->  {eps:.2f} %  {"OK" if eps <= 2.0 else "ZU HOCH"}')

fig, axs = plt.subplots(1, 4, figsize=(24, 5))
for ax, (k, (S, V)) in zip(axs, res.items()):
    ax.plot(S, V, lw=2); ax.invert_xaxis(); ax.set_title(k, fontsize=13)
    ax.set_xlabel('Restweg bis Endlage [mm]'); ax.set_ylabel('Überschneidung [mm³]'); ax.grid(alpha=.3)
plt.suptitle('Einsteck-Simulation: Kontakt nur beim Überfahren der Rastnasen, Endlage spannungsfrei', fontsize=15)
plt.tight_layout(); plt.savefig(sys.argv[2], dpi=70)
