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
# Micro-USB-Platine (Maße aus build3.py) mit Buchse 7,5 x 5,5 x 2,8 (0,6 mm Überstand) und Lötpunkten der 4 Kabel an der
# hinteren Kante (oben 1,5 mm, unten 1,2 mm hoch), in Kassetten-Koordinaten
FP_T = 1.6
PW, PL, PT, OVH, ZP = d['usb_pcb']
y0p = FP_T + OVH
pcb_c = (box(-PW / 2, PW / 2, y0p, y0p + PL, ZP, ZP + PT) + box(-3.75, 3.75, FP_T, FP_T + 5.5, ZP + PT, ZP + PT + 2.8)
         + box(-5.8, 5.8, y0p + PL - 1.6, y0p + PL - 0.2, ZP + PT, ZP + PT + 1.5) + box(-5.8, 5.8, y0p + PL - 1.6, y0p + PL - 0.2, ZP - 1.2, ZP))
cr_c = mk(d['cradle']); crl_c = mk(d['cradle_l']); crr_c = mk(d['cradle_r'])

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
res['Halbschale → Platine'] = sweep('USB-Halbschale links → Platine + rechte Hälfte', crl_c, pcb_c + crr_c, [-1, 0, 0], 10)
res['USB-Einsatz → Körper'] = sweep('USB-Einsatz (beide Hälften) → Körper (Rastarme)', CR, Bd, -dirC, 30)
print(f'  Platine in den Hälften, Endlage: Überschneidung {(pcb_c ^ cr_c).volume():.3f} mm3')
_inn = box(-8.6, 8.6, y0p + PL + 0.1, 25.2, 1.0, 11.0) - cr_c
print(f'  Kabelkammer hinter der Platine: {_inn.volume() / 1000:.2f} cm3 frei')

# Dehnungsnachweis (Biegebalken, eps = 1.5 * t * y / L^2), zulässig für PLA-Schnappverbindungen ca. 2 %
print('\n== Dehnung der Federelemente (zulässig PLA ≈ 2 %) ==')
# t = Dicke an der Wurzel, Auslenkung = Rastüberdeckung, L = Wurzel bis Rastnase (Werte aus build3.py)
rows = [('Brillen-Zunge', 1.2, 0.30, 14.1 - 4.5 - 2.6),
        ('Halszapfen-Segment', 3.4, 0.20, 9.0 - 1.0),
        ('USB-Rastarm (4 Stück)', 1.2, 0.45, 11.75 - 4.0)]
for n, t, y, L in rows:
    eps = 1.5 * t * y / L ** 2 * 100
    print(f'  {n:28s} t={t:.1f} mm  Auslenkung={y:.2f} mm  L={L:.1f} mm  ->  {eps:.2f} %  {"OK" if eps <= 2.0 else "ZU HOCH"}')

fig, axs = plt.subplots(1, 4, figsize=(24, 5))
for ax, (k, (S, V)) in zip(axs, res.items()):
    ax.plot(S, V, lw=2); ax.invert_xaxis(); ax.set_title(k, fontsize=13)
    ax.set_xlabel('Restweg bis Endlage [mm]'); ax.set_ylabel('Überschneidung [mm³]'); ax.grid(alpha=.3)
plt.suptitle('Einsteck-Simulation: Kontakt nur beim Überfahren der Rastnasen, Endlage spannungsfrei', fontsize=15)
plt.tight_layout(); plt.savefig(sys.argv[2], dpi=70)
