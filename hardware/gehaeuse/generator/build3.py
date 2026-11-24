"""Milow (Rastverbindungen) – druckbare Teile:
  KOPF (mehrfarbig, aufrecht auf der Halsfläche)  |  KÖRPER (mehrfarbig)  |  BRILLE (schwarz, Front nach unten)
  BODENDECKEL (schwarz, optional)
"""
import sys, time, pickle, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import catsdf as C
from skimage.measure import marching_cubes, find_contours
import manifold3d as m3
from manifold3d import Manifold, Mesh, CrossSection, JoinType, FillRule

OUT = sys.argv[1] if len(sys.argv) > 1 else 'parts3.pkl'
CACHE = sys.argv[4] if len(sys.argv) > 4 else None
RES = float(sys.argv[2]) if len(sys.argv) > 2 else 0.4
Z_CUT = float(sys.argv[3]) if len(sys.argv) > 3 else 64.0
t0 = time.time()

import os
if CACHE and os.path.exists(CACHE):
    _c = pickle.load(open(CACHE, 'rb'))
    mkm = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
    total = mkm(_c['total']); colorparts = {k: mkm(v) for k, v in _c['colorparts'].items()}
    print('Cache geladen')
else:
    lo = np.array([-44.0, -44.0, -1.2]); hi = np.array([44.0, 32.0, 137.0])
    nx, ny, nz = (np.ceil((hi - lo) / RES)).astype(int) + 1
    xs = lo[0] + np.arange(nx) * RES; ys = lo[1] + np.arange(ny) * RES; zs = lo[2] + np.arange(nz) * RES
    print('grid', nx, ny, nz, f'{nx * ny * nz / 1e6:.1f}M')
    names = ['body'] + C.PRIORITY
    vol = {k: np.empty((nx, ny, nz), np.float32) for k in names}
    X, Y = np.meshgrid(xs, ys, indexing='ij')
    for iz, z in enumerate(zs):
        p = np.stack([X.ravel(), Y.ravel(), np.full(X.size, z)], 1).astype(np.float32)
        P = C.body_parts(p)
        b = C.body(p, P)
        vol['body'][:, :, iz] = b.reshape(nx, ny)
        R = C.regions(p, P)
        for k in C.PRIORITY:
            vol[k][:, :, iz] = np.maximum(R[k], b - 1.5).reshape(nx, ny)
    print('SDF', f'{time.time() - t0:.0f}s')

    def to_manifold(field):
        f = field.copy()
        f[0, :, :] = f[-1, :, :] = 1; f[:, 0, :] = f[:, -1, :] = 1; f[:, :, 0] = f[:, :, -1] = 1
        v, fc, _, _ = marching_cubes(f, level=0.0, spacing=(RES, RES, RES))
        v = v + lo; fc = fc.astype(np.uint32)
        tri = v[fc]
        if np.einsum('ij,ij->i', tri[:, 0], np.cross(tri[:, 1], tri[:, 2])).sum() < 0:
            fc = fc[:, ::-1].copy()
        m = Manifold(Mesh(vert_properties=v.astype(np.float32), tri_verts=fc))
        assert m.status() == m3.Error.NoError, m.status()
        return m

    total = to_manifold(vol['body'])
    inner = to_manifold(vol['body'] + 2.0)
    shell = total - inner
    SHELL_ONLY = {'inner_ear', 'white', 'light', 'black', 'mouth'}
    assigned = Manifold(); colorparts = {}
    for k in C.PRIORITY:
        part = ((shell if k in SHELL_ONLY else total) ^ to_manifold(vol[k])) - assigned
        assigned = assigned + part
        c = C.REGION_COLOR[k]
        colorparts[c] = colorparts.get(c, Manifold()) + part
    # Rest: außen (Haut 2 mm) das Grundfell, innen der Kern in Schwarz - so braucht das Fell-Filament nur die Haut
    rest = total - assigned
    colorparts['fur'] = rest ^ shell
    colorparts['black'] = colorparts.get('black', Manifold()) + (rest - shell)
    print('Farbteile', f'{time.time() - t0:.0f}s')

    if CACHE:
        _d = lambda m: (np.asarray(m.to_mesh().vert_properties)[:, :3].copy(), np.asarray(m.to_mesh().tri_verts).copy())
        pickle.dump({'total': _d(total), 'colorparts': {k: _d(v) for k, v in colorparts.items()}}, open(CACHE, 'wb'))
# ---------------------------------------------------------------- Hilfen
def rr_cs(hw, hh, r, cx=0.0, cy=0.0):
    return CrossSection.square([2 * (hw - r), 2 * (hh - r)], center=True).offset(r, JoinType.Round, circular_segments=64).translate([cx, cy])

def ext(cs, z0, z1):
    return Manifold.extrude(cs, z1 - z0).translate([0, 0, z0])

def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


# Brillen-Kontur als Polygon (u, w)
uu = np.arange(-36, 36, 0.05); ww = np.arange(-22, 22, 0.05)
U, W = np.meshgrid(uu, ww, indexing='ij')
L2 = C.lens2d(U, W)
cont = max(find_contours(L2, 0.0), key=len)
poly = np.stack([uu[0] + cont[:, 0] * 0.05, ww[0] + cont[:, 1] * 0.05], 1)
lens_cs = CrossSection([poly], FillRule.NonZero)
if lens_cs.area() <= 0:
    lens_cs = CrossSection([poly[::-1]], FillRule.NonZero)
lens_cs = lens_cs.simplify(0.01)
print('Brillenkontur', lens_cs.bounds(), 'Fläche', round(lens_cs.area(), 1))

# Lokales Brillen-System (X=u, Y=w, Z=n)  ->  Kopf-lokal (x=u, y=FF+n, z=DISP_Z+w)  ->  Welt
FF, DZ = C.FRAME_FRONT, C.DISP_Z
Lmat = np.array([[1, 0, 0, 0], [0, 0, 1, FF], [0, 1, 0, DZ]], float)
Hm = C.head_to_world_matrix()
def compose(A, B):  # A ∘ B (3x4)
    A4 = np.vstack([A, [0, 0, 0, 1]]); B4 = np.vstack([B, [0, 0, 0, 1]])
    return (A4 @ B4)[:3]
LOC2WORLD = compose(Hm, Lmat)
def loc2world_pt(u, w, n):
    return LOC2WORLD @ np.array([u, w, n, 1.0])


def hull(pts):
    return Manifold.hull_points(np.asarray(pts, float))

# ================================================================ BRILLE (Druckkoordinaten = lokal: X=u, Y=w, Z=n; Front auf dem Bett)
FT, NP, NB, NPCB = C.FRAME_T, C.N_PLATE, C.N_BACK, C.N_PCB
POCKET = 0.3                            # Luft rund ums Display
WI = C.DISP_H / 2 + POCKET              # Innenkante Steckzapfen-Wand (Display-Tasche)
glasses = ext(lens_cs.offset(-0.6, JoinType.Round), 0, 0.6) + ext(lens_cs, 0.6, FT)
glasses += ext(rr_cs(C.PLUG_HW, C.PLUG_HH, C.PLUG_R), FT - 0.5, NB)
glasses -= ext(rr_cs(C.DISP_W / 2 + POCKET, C.DISP_H / 2 + POCKET, C.DISP_R + POCKET), -1, NP)   # Display-Tasche
glasses -= ext(rr_cs(15.2, WI, 2.0), -1, NB + 1)                                           # Durchbruch Stiftleisten (volle Höhe)
for su in (-1, 1):
    for sw in (-1, 1):
        # M2-Langloch, lang in w (Toleranz des 17-mm-Rasters), und Senkung für den Schraubenkopf
        glasses -= ext(rr_cs(1.3, 1.7, 1.2, su * C.HOLE_U, sw * C.HOLE_W), NP - 1, NB + 1)
        glasses -= ext(rr_cs(2.4, 2.8, 2.25, su * C.HOLE_U, sw * C.HOLE_W), NB - 1.2, NB + 1)
    glasses -= box(su * (C.DISP_W / 2 - 3) if su > 0 else -(C.PLUG_HW + 1), (C.PLUG_HW + 1) if su > 0 else -(C.DISP_W / 2 - 3),
                   -6.5, 6.5, NPCB - 2.2, NP + 1.0)                                         # USB-C-Schlitz (beide Seiten, Platz für den Steckerkragen)
# --- Schnapp-Zungen oben und unten im Steckzapfen
TW, SLOT, N_ROOT = 5.0, 0.8, FT + 1.5
T_TH = 1.2                                # Zungendicke
TO = WI + T_TH                            # Außenfläche der Zunge
SHAFT_W = 0.3                             # Luft im Steckschacht oben/unten
W_BUMP = C.PLUG_HH + SHAFT_W + 0.3        # Rastnase: 0,3 mm Überdeckung mit der Schachtwand
for sw in (-1, 1):
    def wb(a, b):
        return (min(sw * a, sw * b), max(sw * a, sw * b))
    w0, w1 = wb(10.9, C.PLUG_HH + 1.0)
    for su in (-1, 1):
        u0, u1 = sorted((su * TW, su * (TW + SLOT)))
        glasses -= box(u0, u1, w0, w1, N_ROOT, NB + 1)                     # Schlitze neben der Zunge
    w0, w1 = wb(10.9, WI)
    glasses -= box(-TW - SLOT, TW + SLOT, w0, w1, N_ROOT, NB + 1)         # Rückplatte von der Zunge trennen
    w0, w1 = wb(TO, C.PLUG_HH + 1.0)
    glasses -= box(-TW, TW, w0, w1, N_ROOT, NB + 1)                        # Zunge außen dünner
    pts = []
    for u in (-TW + 0.3, TW - 0.3):
        # vorn lange Rampe (zum Abziehen, ~36°), hinten kürzere Einführschräge
        for (n, w) in ((NB - 4.6, TO), (NB - 3.1, W_BUMP), (NB - 1.9, W_BUMP), (NB - 0.6, TO - 0.01), (NB - 4.6, TO - 0.3), (NB - 0.6, TO - 0.3)):
            pts.append((u, sw * w, n))
    glasses += hull(pts)                                                   # Rastnase (beidseitig angeschrägt)
print('Brille', round(glasses.volume()), glasses.status(), 'Komponenten', len(glasses.decompose()))

# ================================================================ KOPF-Aussparungen (lokal -> Welt)
head_cut = ext(lens_cs.offset(0.3, JoinType.Round), -20, C.PLATE_N)                         # Mulde Brillenrahmen
head_cut += ext(rr_cs(C.PLUG_HW + 0.15, C.PLUG_HH + SHAFT_W, C.PLUG_R + 0.15), 1.0, NB + 1.0)  # Steckschacht (Platz für Schraubenköpfe)
head_cut += ext(rr_cs(15.5, 11.5, 3.0), NB, NB + 22.0)                                     # Hohlraum Dupont-Stecker
for sw in (-1, 1):                                                                          # Rastnuten für die Nasen
    w0, w1 = sorted((sw * (C.PLUG_HH + SHAFT_W - 0.05), sw * (C.PLUG_HH + SHAFT_W + 0.8)))
    head_cut += box(-TW - 0.5, TW + 0.5, w0, w1, NB - 5.0, NB - 0.3)
head_cut_w = head_cut.transform(LOC2WORLD)
print('head_cut', head_cut_w.status())

# Kabelkanal
T = loc2world_pt(0.0, -8.0, NB + 11.0)
B = np.array([0.0, 2.8, 20.0])
L = np.linalg.norm(T - B); dv = (T - B) / L
def cyl_between(a, b, r):
    v = b - a; Lh = np.linalg.norm(v); d = v / Lh
    ax_ = np.cross([0, 0, 1], d); s = np.linalg.norm(ax_); c = d[2]
    if s < 1e-9:
        Rm = np.eye(3)
    else:
        k = ax_ / s; K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
        Rm = np.eye(3) + s * K + (1 - c) * K @ K
    return Manifold.cylinder(Lh, r, r, 48).transform(np.hstack([Rm, a[:, None]]))
CH_R = 4.0          # nur die offenen Kabelenden gehen durch; dicke Zapfenwand
channel = cyl_between(B, T, CH_R) + Manifold.sphere(CH_R, 48).translate(T.tolist()) + Manifold.sphere(CH_R, 48).translate(B.tolist())
tz = (Z_CUT - B[2]) / dv[2]; PEG_C = B + dv * tz
print('Kanal T', T.round(1), 'Zapfenmitte', PEG_C.round(1))

# ================================================================ HALS: geschlitzter Schnapp-Zapfen (Körper) + Buchse mit Rastnut (Kopf)
PA, PB, PH = 7.5, 7.5, 11.0
BEAD = 0.40                                # Wulst über Zapfen; Buchse +0.2 -> 0.20 mm Rastüberdeckung (Dehnung ~1,6 %)
SLOT_Z0 = 1.0                              # Schlitze ab 1 mm über der Trennfläche -> lange, weiche Federsegmente
ell_cs = lambda a, b: CrossSection.circle(1.0, 96).scale([a, b])
cx_, cy_ = PEG_C[0], PEG_C[1]
peg = Manifold.extrude(ell_cs(PA, PB), 7.5)
peg += Manifold.extrude(ell_cs(PA, PB), 1.0, scale_top=((PA + BEAD) / PA, (PB + BEAD) / PB)).translate([0, 0, 7.5])
peg += Manifold.extrude(ell_cs(PA + BEAD, PB + BEAD), 1.0).translate([0, 0, 8.5])
peg += Manifold.extrude(ell_cs(PA + BEAD, PB + BEAD), 1.5, scale_top=((PA - 0.6) / (PA + BEAD), (PB - 0.6) / (PB + BEAD))).translate([0, 0, 9.5])
peg -= box(-1.0, 1.0, -20, 20, SLOT_Z0, 20)                               # Kreuzschlitz -> 4 federnde Segmente
peg -= box(-20, 20, -1.0, 1.0, SLOT_Z0, 20)
peg = peg.translate([cx_, cy_, Z_CUT])
peg_socket = Manifold.extrude(ell_cs(PA + 0.2, PB + 0.2), PH + 0.4).translate([cx_, cy_, Z_CUT - 0.01])
peg_socket += Manifold.extrude(ell_cs(PA + BEAD + 0.2, PB + BEAD + 0.2), 2.2).translate([cx_, cy_, Z_CUT + 7.8])   # Rastnut
# Verdrehsicherung: zwei starre Nocken neben dem Zapfen (nicht an den federnden Segmenten)
KEY_X0, KEY_X1, KEY_HY, KEY_H = PA + 1.5, PA + 3.3, 1.5, 3.0   # 1 mm Steg zwischen Buchse und Nocken
keys = Manifold()
for s_ in (-1, 1):
    x0_, x1_ = sorted((s_ * KEY_X0, s_ * KEY_X1))
    keys += box(x0_, x1_, -KEY_HY, KEY_HY, -0.01, KEY_H)
keys = keys.translate([cx_, cy_, Z_CUT])
key_sockets = Manifold()
for s_ in (-1, 1):
    x0_, x1_ = sorted((s_ * (KEY_X0 - 0.15), s_ * (KEY_X1 + 0.15)))
    key_sockets += box(x0_, x1_, -KEY_HY - 0.15, KEY_HY + 0.15, -0.01, KEY_H + 0.3)
key_sockets = key_sockets.translate([cx_, cy_, Z_CUT])
peg = peg + keys
peg_socket = peg_socket + key_sockets
print('Zapfen ok', peg.status())

# ================================================================ USB-EINSATZ (Rastkassette am Schwanzansatz)
# Kassetten-Koordinaten: X quer, Y nach innen (0 = Außenfläche Deckplatte), Z hoch (0 = Tunnelboden)
X0, Z0 = 3.0, 12.0
FP_T, D_T = 1.6, 10.0                     # Deckplattendicke, Tunnellänge bis Rastkante
TUN_HW, TUN_H = 10.5, 12.0
FL_HW, FL_Z0, FL_Z1 = 11.5, -1.0, 13.0    # Flansch der Deckplatte
ZF = 1.0                                  # Unterkante Trägerboden
PCB_W, PCB_L, PCB_T, REC_OVH = 13.5, 16.0, 1.6, 0.6
ZP = ZF + 1.2                             # Platinen-Unterseite
WZ = ZP + PCB_T + 1.35                    # Mitte Micro-USB-Buchse
# Außenfläche: tiefste Stelle der Rückenfläche über dem Flansch
gx, gz = np.meshgrid(np.linspace(-FL_HW, FL_HW, 47), np.linspace(FL_Z0, FL_Z1, 29))
ys_ = np.linspace(0, 45, 1801).astype(np.float32)
backs = []
for X_, Z_ in zip(gx.ravel(), gz.ravel()):
    pp = np.stack([np.full_like(ys_, X0 - X_), ys_, np.full_like(ys_, Z0 + Z_)], 1)
    ins = np.where(C.body(pp) < 0)[0]
    backs.append(ys_[ins.max()] if len(ins) else 99)
Y_FACE = float(min(backs)) - 0.2
print('USB-Deckplatte Außenfläche y =', round(Y_FACE, 2), ' max. Rückenfläche', round(float(max(b for b in backs if b < 99)), 2))
CR2W = np.array([[-1, 0, 0, X0], [0, -1, 0, Y_FACE], [0, 0, 1, Z0]], float)   # Kassette -> Welt (180° um z)
CR2PRINT = np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0]], float)      # Kassette -> Druck (Deckplatte unten)

cr = box(-FL_HW, FL_HW, 0, FP_T, FL_Z0, FL_Z1)                                        # Deckplatte mit Flansch
cr -= box(-4.1, 4.1, -1, FP_T + 0.1, WZ - 1.8, WZ + 1.8)                              # Buchsenfenster
cr -= box(-5.9, 5.9, -1, 0.6, WZ - 3.6, WZ + 3.6)                                     # Senkung für Steckerkragen
for s in (-1, 1):                                                                     # Trägerboden vorn, nur außen
    x0_, x1_ = sorted((s * 5.5, s * 8.5)); cr += box(x0_, x1_, FP_T, FP_T + 5.0, ZF, ZF + 1.2)   # (Mitte frei für Lötstellen)
YR_END = FP_T + REC_OVH + PCB_L + 1.8
for s in (-1, 1):
    def xb(a, b): return sorted((s * a, s * b))
    x0_, x1_ = xb(7.0, 8.5); cr += box(x0_, x1_, FP_T, YR_END, ZF, ZP + PCB_T + 0.3 + 1.0)     # Schienenwand
    x0_, x1_ = xb(5.9, 7.05); cr += box(x0_, x1_, FP_T, YR_END, ZF, ZP)                      # Auflage-Leiste
    cr += box(x0_[0] if False else min(x0_, x1_), max(x0_, x1_), FP_T, FP_T + 12.0, ZP + PCB_T + 0.3, ZP + PCB_T + 1.3)  # Niederhalter vorn
    yc = FP_T + REC_OVH + PCB_L + 0.15                                                # Rastnase hinter der Platine
    pts = []
    for z_ in (ZP, ZP + PCB_T + 0.3):
        pts += [(s * 7.01, yc, z_), (s * 6.4, yc, z_), (s * 6.4, yc + 0.3, z_), (s * 7.01, yc + 1.4, z_)]
    cr += hull(pts)
    # Schnapphaken zur Befestigung im Kater
    x0_, x1_ = xb(9.4, 10.3)
    cr += box(x0_, x1_, FP_T - 0.01, FP_T + D_T + 2.4, 3.0, 9.0)
    pts = []
    for z_ in (3.0, 9.0):
        # gerade Rastfläche hinter der Tunnelkante (hält sicher), Lösen mit Schraubendreher an der Hebelkerbe
        pts += [(s * 10.29, FP_T + D_T + 0.15, z_), (s * 11.1, FP_T + D_T + 0.15, z_), (s * 11.1, FP_T + D_T + 1.0, z_), (s * 10.29, FP_T + D_T + 2.4, z_)]
    cr += hull(pts)
print('USB-Kassette', round(cr.volume()), cr.status(), 'Komponenten', len(cr.decompose()))

usb_body_cut = box(-FL_HW - 0.15, FL_HW + 0.15, -30, FP_T, FL_Z0 - 0.15, FL_Z1 + 0.15)   # Flansch-Senkung (außen offen)
usb_body_cut += box(-3.0, 3.0, -30, FP_T, FL_Z0 - 1.6, FL_Z0)                           # Hebelkerbe unter dem Flansch
usb_body_cut += box(-TUN_HW, TUN_HW, FP_T - 0.1, FP_T + D_T, 0, TUN_H)               # Tunnel
Y_IN = Y_FACE - 2.0
usb_body_cut += box(-12.8, 12.8, FP_T + D_T, Y_IN, -0.5, TUN_H + 0.5)               # Raum hinter der Rastkante
usb_body_cut = usb_body_cut.transform(CR2W)
cradle_w = cr.transform(CR2W)
# Hohlraum im Körper (Platz für Kabelreserve): konvexe Hülle aus Ellipsoid und unterem Stück des Kabelkanals.
# So läuft die Decke mit >= 62° Neigung glatt in den Kanal - selbsttragend, ohne Kehle, in der der Slicer sonst
# einen Stützfaden setzt (eine flache Kuppel bräuchte innen Stützen, die man nie wieder herausbekommt)
CAV_C, CAV_R = np.array([2.0, 4.0, 18.0]), np.array([11.0, 10.0, 14.0])
_t44 = B + dv * ((44.0 - B[2]) / dv[2])
body_cav = (Manifold.sphere(1.0, 96).scale(CAV_R.tolist()).translate(CAV_C.tolist()) + cyl_between(B, _t44, CH_R)).hull()

# ================================================================ Aufteilen
above = box(-100, 100, -100, 100, Z_CUT, 300)
below = box(-100, 100, -100, 100, -10, Z_CUT)
head_parts, body_parts = {}, {}
for c, m in colorparts.items():
    h = (m ^ above) - head_cut_w - channel - peg_socket
    b = (m ^ below) - channel - body_cav - usb_body_cut
    if c == 'black':                   # Halszapfen: steckt im Kopf, gehört zum schwarzen Kern
        b = b + (peg - channel)
    if h.volume() > 1: head_parts[c] = h
    if b.volume() > 1: body_parts[c] = b

def clean(m, minvol=0.5):
    out = Manifold()
    for c in m.decompose():
        if c.volume() >= minvol: out = out + c
    return out
head_parts = {c: clean(m) for c, m in head_parts.items()}
body_parts = {c: clean(m) for c, m in body_parts.items()}
H_all = (total ^ above) - head_cut_w - channel - peg_socket
B_all = (total ^ below) - channel - body_cav - usb_body_cut + (peg - channel)
for nm, m in (('KOPF', H_all), ('KÖRPER', B_all), ('BRILLE', glasses), ('USB-KASSETTE', cr)):
    vols = sorted((round(c.volume(), 1) for c in m.decompose()), reverse=True)
    print(f'{nm}: Komponenten {len(vols)}  größte {vols[:4]}')
# Kollisionsprüfungen im Zusammenbau
print('Kollision Kassette/Körper  [mm3]:', round((cradle_w ^ B_all).volume(), 3))
print('Kollision Zapfen/Kopf      [mm3]:', round((peg ^ H_all).volume(), 3))
print('Kollision Brille/Kopf      [mm3]:', round((glasses.transform(LOC2WORLD) ^ H_all).volume(), 3))
# Überdeckung der Rastnasen (soll > 0: rastet)
print('Rastüberdeckung Haken/Tunnelwand:', round(11.1 - TUN_HW, 2), 'mm; Brillennase/Schacht:', round(W_BUMP - (C.PLUG_HH + SHAFT_W), 2),
      'mm; Zapfenwulst/Buchse:', round(BEAD - 0.2, 2), 'mm')
for nm, dd in (('KOPF', head_parts), ('KÖRPER', body_parts)):
    for c, m in dd.items():
        print(f'{nm:7s} {c:6s} tris {m.num_tri():8d}  vol {m.volume():9.0f} mm3  status {m.status()}')

# ================================================================ Stützensperren (für die Bambu-Projekte)
# Räume, in denen keine Stützen stehen dürfen. Etwas größer als die Hohlräume und 1 mm über deren Decken hinaus:
# Bambu Studio prüft die Überhangfläche knapp oberhalb der Decke.
GROW = 0.5
blk = Manifold.extrude(ell_cs(PA + BEAD + 0.2 + GROW, PB + BEAD + 0.2 + GROW), PH + 0.4 + 1.0).translate([cx_, cy_, Z_CUT - 0.01])
for s_ in (-1, 1):
    x0_, x1_ = sorted((s_ * (KEY_X0 - 0.15 - GROW), s_ * (KEY_X1 + 0.15 + GROW)))
    blk += box(x0_, x1_, -KEY_HY - 0.15 - GROW, KEY_HY + 0.15 + GROW, -0.01, KEY_H + 0.3 + 1.0).translate([cx_, cy_, Z_CUT])
blk += cyl_between(B, T, CH_R + GROW) + Manifold.sphere(CH_R + GROW, 48).translate(T.tolist())
# auch der Stecker-Hohlraum hinter dem Display: sonst wächst ein Baumstützen-Stamm vom Druckbett durch Halsbuchse
# und Kanal nach oben zu seiner Decke (die Decke wird stattdessen als Brücke gedruckt)
blk += ext(rr_cs(15.5 + GROW, 11.5 + GROW, 3.0 + GROW), NB - 0.2, NB + 22.0 + GROW).transform(LOC2WORLD)
# und der Brillenschacht selbst (seine Decke ist eine 14-mm-Brücke) - von der Rahmenfront an, nicht davor
blk += ext(rr_cs(C.PLUG_HW + 0.15 + GROW, C.PLUG_HH + SHAFT_W + 0.8 + GROW, C.PLUG_R + GROW), 0.0, NB + 1.0 + GROW).transform(LOC2WORLD)
head_blocker = (blk ^ above).simplify(0.05)
# Körper: Hohlraum, Kabelkanal und USB-Tunnel innen (der Einsatz deckt ihn später ab; seine Decke ist eine kurze
# Brücke) - nicht die Flansch-Senkung außen, dort dürfen Stützen für den Schwanz stehen
usb_inside = (box(-TUN_HW, TUN_HW, FP_T, FP_T + D_T, 0, TUN_H) + box(-12.8, 12.8, FP_T + D_T, Y_IN, -0.5, TUN_H + 0.5)).transform(CR2W)
body_blocker = ((body_cav + cyl_between(B, T, CH_R + GROW) + Manifold.sphere(CH_R + GROW, 48).translate(B.tolist())
                 + usb_inside) ^ below).simplify(0.05)

def dump(m):
    mm = m.to_mesh()
    return (np.asarray(mm.vert_properties)[:, :3].copy(), np.asarray(mm.tri_verts).copy())
pickle.dump({'head': {c: dump(m) for c, m in head_parts.items()},
             'body': {c: dump(m) for c, m in body_parts.items()},
             'glasses': dump(glasses), 'cradle': dump(cr),
             'head_all': dump(H_all), 'body_all': dump(B_all),
             'head_blocker': dump(head_blocker), 'body_cavities': dump(body_blocker),
             'loc2world': LOC2WORLD, 'cr2world': CR2W, 'cr2print': CR2PRINT,
             'peg_center': PEG_C, 'channel': (B, T, CH_R),
             'shaft': (C.PLUG_HW + 0.15, C.PLUG_HH + SHAFT_W, C.PLUG_R + 0.15, 1.0, NB + 1.0),
             'socket': (PA + 0.2, PB + 0.2, PH + 0.4), 'peg_ab': (PA, PB), 'plate_n': C.PLATE_N,
             'z_cut': Z_CUT}, open(OUT, 'wb'))
print('fertig', f'{time.time() - t0:.0f}s')
