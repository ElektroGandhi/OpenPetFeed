"""Milow (Rastverbindungen) – druckbare Teile:
  KOPF (mehrfarbig, aufrecht auf der Halsfläche)  |  KÖRPER (mehrfarbig)  |  BRILLE (schwarz, Front nach unten)
  BODENDECKEL (schwarz, optional)
"""
import sys, time, pickle, collections, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import catsdf as C
from skimage.measure import marching_cubes, find_contours
import manifold3d as m3
from manifold3d import Manifold, Mesh, CrossSection, JoinType, FillRule

OUT = sys.argv[1] if len(sys.argv) > 1 else 'parts3.pkl'
T_IN, C_SIDE, C_BOT = 2.4, 0.15, 0.2      # Steckteile: Schalendicke, Luft seitlich / am Taschenboden
T_KOPF, T_NACKEN, NACKEN_H = 1.6, 1.2, 8.0  # am Kopf dünnere Schalen (Wand über Steckerhohlraum und Halsbuchse)
RAND_H = 3.0                               # Kopfteile erst ab 3 mm über der Trennfläche (Wand um die Halsbuchse)
# eigene Schalendicke: Kinn oberhalb der Halsbuchse 2,0 mm (Platz für Stifte), darunter wie der übrige Kopf
T_BUEGEL = 3.2   # Bügelbänder: 2 mm erhaben + 1,2 mm im Kopf. Mit 1,6 mm (wie der Kopf) brachen sie beim Aufsetzen ab
T_EIGEN = {'chin': lambda z: np.where(np.asarray(z, float) > Z_CUT + 12.0, 2.0, t_schale(z)),
           'buegel': lambda z: np.full(np.shape(z), T_BUEGEL)}
def t_schale(z):
    """Schalendicke abhängig von der Höhe (Körper 2,4 mm; Kopf 1,6 mm, im Nacken 1,2 mm)"""
    z = np.asarray(z, float)
    return np.where(z < Z_CUT, T_IN, np.where(z < Z_CUT + NACKEN_H, T_NACKEN, T_KOPF))
CACHE = sys.argv[4] if len(sys.argv) > 4 else None
RES = float(sys.argv[2]) if len(sys.argv) > 2 else 0.4
Z_CUT = float(sys.argv[3]) if len(sys.argv) > 3 else 64.0
t0 = time.time()

import os
if CACHE and os.path.exists(CACHE):
    _c = pickle.load(open(CACHE, 'rb'))
    mkm = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
    total = mkm(_c['total']); colorparts = {k: mkm(v) for k, v in _c['colorparts'].items()}
    pieces = {k: mkm(v) for k, v in _c.get('pieces', {}).items()}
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
    pieces = {}
    if getattr(C, 'EINLEGER', False):
        # Steckteile: Schalen (2,4 mm) und Vollteile, jeweils in einer Tasche des dunkelbraunen Grundkörpers.
        # Tasche = Teil + 0,15 mm seitlich + 0,2 mm am Boden. Mund = Rille. Vorrang: frühere Bereiche zuerst.
        Tz = t_schale(zs).astype(np.float32)[None, None, :]
        inner_in = to_manifold(vol['body'] + Tz)
        shell_in = total - inner_in
        shell_pk = total - to_manifold(vol['body'] + Tz + C_BOT)
        schalen = {}
        for k, tf in T_EIGEN.items():
            tk = tf(zs).astype(np.float32)[None, None, :]
            schalen[k] = (total - to_manifold(vol['body'] + tk), total - to_manifold(vol['body'] + tk + C_BOT))
        groove = (total - to_manifold(vol['body'] + 0.8))
        taken = Manifold(); cut = Manifold(); pockets = {}
        for k in C.PRIORITY:
            art = C.EINLEGER_ART[k]
            if art == 'paint': continue          # gedruckte Farben (AMS-Zone): unten nach den Steckteilen
            reg = to_manifold(vol[k])
            if art == 'groove':
                cut = cut + (groove ^ reg)
                continue
            reg_x = to_manifold(vol[k] - C_SIDE)
            s_in, s_pk = schalen.get(k, (shell_in, shell_pk))
            src = s_in if art == 'shell' else total
            pk = (s_pk if art == 'shell' else total) ^ reg_x
            # Taschen anderer Teile abziehen; Bereiche desselben Teils (Kappe + Ohren) bleiben verbunden
            andere = Manifold()
            for k2, pk2 in pockets.items():
                if C.EINLEGER_TEIL.get(k2) != C.EINLEGER_TEIL.get(k): andere = andere + pk2
            pieces[k] = (src ^ reg) - andere
            pockets[k] = pk
            taken = taken + pk
        # Rand über der Trennfläche bleibt Grundmaterial (Wand um die Halsbuchse), dort sitzt kein Steckteil
        # Mischdruck: Farben der AMS-Zone als Haut (HAUT_T tief), ohne Taschen; Vorrang wie in C.PRIORITY
        painted = Manifold(); paint_parts = {}
        if getattr(C, 'MISCH', False):
            haut = total - to_manifold(vol['body'] + C.HAUT_T)
            for k in C.PRIORITY:
                if C.EINLEGER_ART[k] != 'paint': continue
                part = (haut ^ to_manifold(vol[k])) - painted - taken - cut
                painted = painted + part
                c = C.EINLEGER_COLOR[k]
                paint_parts[c] = paint_parts.get(c, Manifold()) + part
            print('gedruckte Farben', {c: round(m.volume()) for c, m in paint_parts.items()}, f'{time.time() - t0:.0f}s')
        rand = Manifold.cube([200.0, 200.0, RAND_H]).translate([-100.0, -100.0, Z_CUT])
        colorparts = {C.BASE_COLOR: (total - taken - cut - painted) + ((total ^ rand) - cut - painted - taken)}
        for c, m in paint_parts.items():
            colorparts[c] = colorparts.get(c, Manifold()) + m
        pieces = {k: m - cut for k, m in pieces.items() if m.volume() > 1}
        print('Steckteile', {k: round(m.volume()) for k, m in pieces.items()}, f'{time.time() - t0:.0f}s')
    else:
        inner = to_manifold(vol['body'] + 2.0)
        shell = total - inner
        SHELL_ONLY = {'inner_ear', 'white', 'stripes', 'muzzle', 'mouth'}
        assigned = Manifold(); colorparts = {}
        for k in C.PRIORITY:
            part = ((shell if k in SHELL_ONLY else total) ^ to_manifold(vol[k])) - assigned
            assigned = assigned + part
            c = C.REGION_COLOR[k]
            colorparts[c] = colorparts.get(c, Manifold()) + part
        # Rest: Grundfell und Kern
        colorparts[C.BASE_COLOR] = colorparts.get(C.BASE_COLOR, Manifold()) + (total - assigned)
    print('Farbteile', f'{time.time() - t0:.0f}s')

    if CACHE:
        _d = lambda m: (np.asarray(m.to_mesh().vert_properties)[:, :3].copy(), np.asarray(m.to_mesh().tri_verts).copy())
        pickle.dump({'total': _d(total), 'colorparts': {k: _d(v) for k, v in colorparts.items()},
                     'pieces': {k: _d(v) for k, v in pieces.items()}}, open(CACHE, 'wb'))
# ---------------------------------------------------------------- Hilfen
def rr_cs(hw, hh, r, cx=0.0, cy=0.0):
    return CrossSection.square([2 * (hw - r), 2 * (hh - r)], center=True).offset(r, JoinType.Round, circular_segments=64).translate([cx, cy])

def ext(cs, z0, z1):
    return Manifold.extrude(cs, z1 - z0).translate([0, 0, z0])

def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


# Brillen-Konturen als Polygon (u, w)
uu = np.arange(-36, 36, 0.05); ww = np.arange(-24, 24, 0.05)
U, W = np.meshgrid(uu, ww, indexing='ij')
def kontur_cs(F):
    cont = max(find_contours(F, 0.0), key=len)
    poly = np.stack([uu[0] + cont[:, 0] * 0.05, ww[0] + cont[:, 1] * 0.05], 1)
    cs = CrossSection([poly], FillRule.NonZero)
    if cs.area() <= 0:
        cs = CrossSection([poly[::-1]], FillRule.NonZero)
    return cs.simplify(0.01)
visor_cs = kontur_cs(C.visor2d(U, W))                    # Außenkontur Brillenfront und Manschette
print('Brillenkontur', visor_cs.bounds(), 'Fläche', round(visor_cs.area(), 1))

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
glasses = ext(visor_cs.offset(-0.6, JoinType.Round), 0, 0.6) + ext(visor_cs, 0.6, FT)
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
head_cut = ext(visor_cs.offset(0.3, JoinType.Round), -20, C.PLATE_N)                        # Mulde Brillenrahmen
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
def cyl_between(a, b, r, seg=48):
    v = b - a; Lh = np.linalg.norm(v); d = v / Lh
    ax_ = np.cross([0, 0, 1], d); s = np.linalg.norm(ax_); c = d[2]
    if s < 1e-9:
        Rm = np.eye(3)
    else:
        k = ax_ / s; K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
        Rm = np.eye(3) + s * K + (1 - c) * K @ K
    return Manifold.cylinder(Lh, r, r, seg).transform(np.hstack([Rm, a[:, None]]))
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
PCB_W, PCB_L, PCB_T, REC_OVH = 15.0, 14.0, 1.6, 0.6   # Micro-USB-Platine 15 breit (Buchsenkante) x 14 tief
ZP = 4.0                                  # Platinen-Unterseite (Platz für Lötstellen und Beinchen darunter)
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

# Seit 1.5.0: zwei Halbschalen statt Kassette mit Schienen. Die Stege der alten Kassette standen beim Druck senkrecht
# (Deckplatte auf dem Bett) und brachen quer zu den Schichten. Jetzt liegt jede Hälfte auf ihrer Trennfläche (x = 0):
# Nuten, Kammer und Rastarme liegen in den Schichten. Die Platine liegt mit ihren Kanten in den Nuten beider Hälften und
# richtet sie zueinander aus; zusammen mit der Platine verschwinden beide ganz im Tunnel. Hinten eine Kammer für die
# Kabelreserve (4 Kabel), Ausgang geteilt, damit die schon angelöteten Kabel nur eingelegt werden.
SH_HW, SH_Z0, SH_Z1 = TUN_HW - 0.15, 0.15, TUN_H - 0.15         # Schale im Tunnel: 0,15 mm Luft je Seite
Y_SH1 = 21.3                                                    # voller Querschnitt bis hier (frei bis 21,5)
Y_SH2, SH2_HW, SH2_Z0, SH2_Z1 = 23.5, 8.4, 1.1, 10.9            # Stufe 17 x 9,8 (frei 17 x 10 bis 23,75)
Y_SH3, SH3_HW, SH3_Z0, SH3_Z1 = 25.2, 7.4, 1.6, 10.4            # Stufe 15 x 8,8 (frei 15 x 9 bis 25,5)
Y_PCB0 = FP_T + REC_OVH; Y_PCB1 = Y_PCB0 + PCB_L                 # Platine y 2,2 ... 16,2
shell = box(-FL_HW, FL_HW, 0, FP_T, FL_Z0, FL_Z1)                                     # Deckplatte mit Flansch
shell += box(-SH_HW, SH_HW, FP_T - 0.01, Y_SH1, SH_Z0, SH_Z1)
shell += box(-SH2_HW, SH2_HW, Y_SH1 - 0.01, Y_SH2, SH2_Z0, SH2_Z1)
shell += box(-SH3_HW, SH3_HW, Y_SH2 - 0.01, Y_SH3, SH3_Z0, SH3_Z1)
shell -= box(-4.1, 4.1, -1, FP_T + 0.1, WZ - 1.8, WZ + 1.8)                           # Buchsenfenster
shell -= box(-5.9, 5.9, -1, 0.6, WZ - 3.6, WZ + 3.6)                                  # Senkung für Steckerkragen
shell -= box(-PCB_W / 2 - 0.15, PCB_W / 2 + 0.15, Y_PCB0 - 0.15, Y_PCB1 + 0.15, ZP - 0.1, ZP + PCB_T + 0.1)  # Nut
shell -= box(-6.4, 6.4, FP_T - 0.01, Y_PCB1 + 0.15, ZP, ZP + PCB_T + 3.2)              # über der Platine: Buchse, Lötstellen
shell -= box(-5.0, 5.0, FP_T - 0.01, 14.5, ZP - 1.8, ZP)                               # darunter vorn: Buchsenbeine
shell -= box(-6.4, 6.4, 14.5, Y_PCB1 + 0.15, ZP - 1.8, ZP)                             # darunter hinten: Lötpunkte der Kabel
shell -= box(-8.6, 8.6, Y_PCB1 + 0.1, Y_SH1, 1.9, 10.1)                                # Kabelkammer
shell -= box(-6.6, 6.6, Y_SH1 - 0.1, Y_SH2, 2.6, 9.4)                            # Kabelkammer, hinterer Teil
shell -= box(-4.0, 4.0, Y_SH2 - 0.1, Y_SH3 + 1, 3.0, 7.0)                              # Ausgang (8 x 4 mm, geteilt)
# Anschlag hinter der Platine (3.1, Rückmeldung nach dem Druck): Die Kabelkammer ist breiter als die Platine und schnitt
# das hintere Ende der Nut weg - beim Einstecken rutschte die Platine nach innen. Je Seite eine Schulter 1,5 mm tief,
# außerhalb des Kabelabgangs (|x| >= 6,5), die Platinenkante (|x| bis 7,5) liegt 1 mm daran an.
for sx in (-1, 1):
    shell += box(*sorted((sx * 6.5, sx * 8.7)), Y_PCB1 + 0.15, Y_PCB1 + 1.65, ZP - 0.6, ZP + PCB_T + 1.2)
# Rastarme oben und unten an jeder Hälfte: liegen längs (y), federn in z - im Druck liegen sie in den Schichten.
ARM_X0, ARM_Y0, ARM_Y1, ARM_T, ARM_SLOT = 6.6, 4.0, 13.4, 1.2, 0.6
ARM_BUMP = TUN_H + 0.45 - SH_Z1                                  # Rastnase: oberste Kante 0,05 mm unter dem Raum dahinter
Y_LATCH = FP_T + D_T + 0.15                                      # Rastfläche 0,15 mm hinter der Tunnelkante
arms = Manifold()
for sz in (1, -1):                                               # oben / unten
    zt = SH_Z1 if sz > 0 else SH_Z0                              # Außenfläche
    zi = zt - sz * ARM_T                                         # Innenseite des Arms
    for sx in (-1, 1):
        x0_, x1_ = sorted((sx * (ARM_X0 - ARM_SLOT), sx * (SH_HW + 1)))
        shell -= box(x0_, x1_, ARM_Y0, ARM_Y1 + 1, *sorted((zi, zi - sz * ARM_SLOT)))      # Spalt unter dem Arm
        x0_, x1_ = sorted((sx * (ARM_X0 - ARM_SLOT), sx * ARM_X0))
        shell -= box(x0_, x1_, ARM_Y0, ARM_Y1 + 1, *sorted((zt + sz, zi - sz * ARM_SLOT)))  # Spalt innen neben dem Arm
        x0_, x1_ = sorted((sx * ARM_X0, sx * SH_HW))
        shell -= box(x0_, x1_, ARM_Y1, ARM_Y1 + 1, *sorted((zt + sz, zi - sz * ARM_SLOT)))  # Armende frei
        pts = []
        for xx in (x0_, x1_):
            # Rastfläche 60° (hält den Stecker, löst sich beim Hebeln an der Kerbe), dann flach, dann Einführschräge
            pts += [(xx, Y_LATCH, zt), (xx, Y_LATCH + 0.26, zt + sz * ARM_BUMP), (xx, Y_LATCH + 0.6, zt + sz * ARM_BUMP),
                    (xx, ARM_Y1, zt), (xx, ARM_Y1 - 0.2, zi + sz * 0.3), (xx, Y_LATCH, zi + sz * 0.3)]
        arms += hull(pts)
shell += arms
cr_l = shell ^ box(-30, 0, -5, 40, -10, 25)
cr_r = shell ^ box(0, 30, -5, 40, -10, 25)
cr = cr_l + cr_r
CR2PRINT_L = np.array([[0, 0, -1, 0], [0, 1, 0, 0], [-1, 0, 0, 0]], float)   # Trennfläche aufs Bett (x -> -z)
CR2PRINT_R = np.array([[0, 0, 1, 0], [0, 1, 0, 0], [1, 0, 0, 0]], float)     # (x -> +z)
for nm_, h_ in (('links', cr_l), ('rechts', cr_r)):
    print(f'USB-Halbschale {nm_}', round(h_.volume()), h_.status(), 'Komponenten', len(h_.decompose()))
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
    if c == C.BASE_COLOR:              # Halszapfen: steckt im Kopf, gehört zum Kern
        b = b + (peg - channel)
    if h.volume() > 1: head_parts[c] = h
    if b.volume() > 1: body_parts[c] = b

def clean(m, minvol=2.0):
    out = Manifold()
    for c in m.decompose():
        if c.volume() >= minvol: out = out + c
    return out
def clean_farben(parts):
    out = {}; rest = Manifold()
    for c, m in parts.items():
        keep = Manifold()
        for comp in m.decompose():
            if comp.volume() >= 2.0 or c == C.BASE_COLOR: keep = keep + comp
            else: rest = rest + comp
        out[c] = keep
    if C.BASE_COLOR in out: out[C.BASE_COLOR] = out[C.BASE_COLOR] + rest
    return {c: m for c, m in out.items() if m.volume() > 0.5}
head_parts = clean_farben(head_parts)
body_parts = clean_farben(body_parts)
H_all = (total ^ above) - head_cut_w - channel - peg_socket
B_all = (total ^ below) - channel - body_cav - usb_body_cut + (peg - channel)

# ================================================================ Brillengehäuse (schwarz, Teil der Steckbrille)
# Ring zwischen Steckzapfen und Brillenkontur, von der Front bis an die Haut (0,2 mm Luft). Zugeschnitten mit der
# Kopfhülle VOR den Schachtschnitten: im Kopf bleibt die Luft zwischen Zapfen und Schacht frei.
W2L = np.linalg.inv(np.vstack([LOC2WORLD, [0, 0, 0, 1]]))[:3]
kopf_huelle = (total ^ above).transform(W2L)
manschette = ext(visor_cs - rr_cs(C.PLUG_HW, C.PLUG_HH, C.PLUG_R), FT - 0.3, C.PLATE_TIEF)
manschette = manschette - kopf_huelle - kopf_huelle.translate([0, 0, -0.2])
for du, dw in ((0.2, 0), (-0.2, 0), (0, 0.2), (0, -0.2)):
    manschette = manschette - kopf_huelle.translate([du, dw, -0.2])
for sw in (-1, 1):   # Freiraum über den Schnapp-Zungen: sie federn beim Einstecken nach außen
    w0, w1 = sorted((sw * C.PLUG_HH, sw * (C.PLUG_HH + 1.5)))
    manschette = manschette - box(-TW - SLOT - 0.5, TW + SLOT + 0.5, w0, w1, N_ROOT, NB + 1)
glasses = max((glasses + manschette).decompose(), key=lambda c: c.volume())
print('Brille mit Gehäuse', round(glasses.volume()), glasses.status(), 'Komponenten', len(glasses.decompose()))

# ================================================================ Steckteile: Seite, Einsteckrichtung, Stifte
# Jedes Steckteil ist einfarbig und wird entlang einer Richtung d (nach außen) in seine Tasche geschoben; Stifte
# (Ø 3 mm) parallel zu d stecken in Bohrungen (Ø 3,2 mm) im Grundkörper. Pfoten: Vollteile, von unten eingesteckt.
PIN_R, PIN_IN, PIN_OUT, HOLE_R, HOLE_D = 1.5, 1.2, 4.3, 1.6, 5.0
SOCKEL_R, SOCKEL_H = 2.4, 0.8
RIPPE = 0.25                               # Quetschrippen: dreieckiges Prisma, Ecken 0,25 mm über dem Stift

def stift(a, b, r):
    """Stift von a nach b mit drei Quetschrippen (Presssitz in der Bohrung Ø 3,2 mm)"""
    v = np.asarray(b) - np.asarray(a); L_ = np.linalg.norm(v); u = v / L_
    a2 = np.asarray(a) + u * min(1.0, 0.3 * L_)
    return cyl_between(np.asarray(a), np.asarray(b), r) + cyl_between(a2, np.asarray(b) - u * 0.6, r + RIPPE, seg=3)
KOPF_TEILE = {'nose', 'chin', 'ears', 'cap', 'buegel', 'inner_ear'}
B0 = C.BASE_COLOR

def mesh_np(m):
    mm = m.to_mesh()
    return np.asarray(mm.vert_properties)[:, :3].astype(np.float64), np.asarray(mm.tri_verts)

# Aufsetzrichtung der Kopfkappe fest (Kopf-Koordinaten): nach Messung 1.4.2 frei nach 6 mm Weg statt nach > 10 mm
# (mittlere Normale [0.15, 0.79, 0.59] ließ den linken Rand um den Kopf greifen)
KAPPE_D = np.array([0.0, 0.79, 0.2]) / np.linalg.norm([0.0, 0.79, 0.2])

def mean_dir(m, dv_=None):
    """mittlere Außennormale (flächengewichtet, oder fest vorgegeben) und Anteil hinterschnittener Außenfläche"""
    v, f = mesh_np(m); tri = v[f]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); a = np.linalg.norm(n, axis=1); n /= a[:, None] + 1e-12
    outer = np.abs(C.body(tri.mean(1).astype(np.float32))) < 0.35
    if dv_ is None: dv_ = (n[outer] * a[outer, None]).sum(0); dv_ /= np.linalg.norm(dv_)
    under = a[outer][(n[outer] @ dv_) < -0.05].sum() / max(a[outer].sum(), 1e-9)
    return dv_, float(under), float(a[outer].sum() / 2)

def fps(pts, k, min_d):
    if not len(pts): return []
    out = [int(np.argmax(pts[:, 2]))]
    dist = np.linalg.norm(pts - pts[out[0]], axis=1)
    while len(out) < k:
        i = int(np.argmax(dist))
        if dist[i] < min_d: break
        out.append(i); dist = np.minimum(dist, np.linalg.norm(pts - pts[i], axis=1))
    return out

stueck = {}
above_teile = box(-100, 100, -100, 100, Z_CUT + RAND_H, 300)
if pieces:
    side_cut = {'head': head_cut_w + channel + peg_socket, 'body': channel + body_cav + usb_body_cut}
    groups = {}
    for k, m in pieces.items():
        side = 'head' if k in KOPF_TEILE else 'body'
        # Kopfteile erst RAND_H über der Trennfläche: sonst wird die Wand um die Halsbuchse zu dünn
        m = clean((m ^ (above_teile if side == 'head' else below)) - side_cut[side])
        if m.volume() < 1: continue
        groups.setdefault(C.EINLEGER_TEIL[k], []).append((k, m, side))
    # Innenohren stecken in den Ohren der Kopfkappe (nicht im Grundkörper): erst nach der Kopfkappe bearbeiten
    for name, lst in sorted(groups.items(), key=lambda g: g[0] == 'Innenohr'):
        side = lst[0][2]
        keys = [k for k, _, _ in lst]
        m = Manifold()
        for _, mm_, _ in lst: m = m + mm_
        teilen = name in ('Pfote', 'Buegel', 'Innenohr')        # je Seite ein eigenes Teil
        blobs = sorted(m.decompose(), key=lambda b: tuple(np.round(b.bounding_box()[:2], 0))) if teilen else [m]
        for bi, blob in enumerate(blobs):
            if teilen and blob.volume() < 20: continue
            nm = f'{name}_{bi + 1}' if teilen else name
            if name == 'Pfote':
                d_, under, area = np.array([0.0, 0.0, -1.0]), 0.0, 0.0
            else:
                d_, under, area = mean_dir(blob, KAPPE_D if name == 'Kopfkappe' else None)
            base = head_parts[B0] if side == 'head' else body_parts[B0]
            if name == 'Innenohr': base = stueck['Kopfkappe']['mesh'] + head_parts[B0]   # Ohr oder Ohransatz
            # Kandidaten für Stifte
            v, _ = mesh_np(blob)
            if C.EINLEGER_ART[keys[-1]] == 'shell' or name == 'Kopfkappe':
                shell_key = [k for k in keys if C.EINLEGER_ART[k] == 'shell'][0]
                bd = C.body(v.astype(np.float32))
                tf = T_EIGEN.get(shell_key, t_schale)
                cand = v[np.abs(bd + tf(v[:, 2])) < 0.35]
                if name == 'Buegel': cand = v[bd < -(T_BUEGEL - 0.8)]   # Innenfläche liegt auf dem Rand des Bügelbereichs
                if len(cand):
                    Rr = C.regions(cand.astype(np.float32))[shell_key]
                    cand = cand[Rr <= (-4.0 if area > 1500 else -1.2 if name == 'Innenohr' else 1.0 if name == 'Buegel' else -2.0)]   # kleine Teile: näher an den Rand
                want = int(np.clip(area / 1500 + 1, 2, 6))
                if name == 'Innenohr': want = 1   # ein Stift; gegen Verdrehen hält die unrunde Tasche
                if name == 'Buegel': want = 1     # schmales Band: ein Stift in der Mitte, die gebogene Tasche führt die Enden
                order = fps(cand, 60, 2.0 if name == 'Buegel' else 3.0 if name == 'Innenohr' else 11.0)   # Bügel: schmales Band, dichter suchen
                pts = [cand[i] for i in order]
            elif name == 'Pfote':
                # senkrechte Stifte: Stellen über der Grundfläche, an denen die Pfote oben in das Bein übergeht
                bb = blob.bounding_box()
                gx_, gy_ = np.meshgrid(np.arange(bb[0] + 3, bb[3] - 3, 2.0), np.arange(bb[1] + 3, bb[4] - 3, 2.0))
                cols = []
                for cx2, cy2 in zip(gx_.ravel(), gy_.ravel()):
                    col = v[np.linalg.norm(v[:, :2] - [cx2, cy2], axis=1) < 2.0]
                    if len(col) > 3: cols.append(np.array([cx2, cy2, col[:, 2].max()]))
                cols = np.array(cols) if cols else np.zeros((0, 3))
                order = np.argsort(-cols[:, 2]) if len(cols) else []
                pts = [cols[i] for i in order]; want = 2
            else:   # Nase: steckt als Zapfen in ihrer Tasche (zu klein für einen Stift; notfalls ein Tropfen Kleber)
                pts = []; want = 0
            pins = []; holes = Manifold(); grund = collections.Counter()
            klein = name in ('Nase', 'Innenohr')                                 # kleine Teile: kurzer, dünner Stift
            r_pin, r_hole = (0.9, 1.0) if name == 'Innenohr' else (1.0, 1.1) if klein else (PIN_R, HOLE_R)
            p_out, h_d = (1.6, 2.0) if name == 'Innenohr' else (2.0, 2.6) if klein else (PIN_OUT, HOLE_D)
            for P in pts:
                if len(pins) >= want: break
                if name == 'Pfote':
                    root = cyl_between(P - np.array([0, 0, 3.0]), P, r_pin); peg_ = stift(P - np.array([0, 0, 3.0]), P + np.array([0, 0, PIN_OUT]), r_pin)
                    hole = cyl_between(P - np.array([0, 0, 3.3]), P + np.array([0, 0, HOLE_D]), r_hole)
                else:
                    # Stiftsockel: Scheibe Ø 4,8 mm, 0,8 mm hoch, auf der Innenseite der Schale - der Stift wächst aus
                    # dem Sockel (auch dünne Schalen tragen ihn), der Sockel sitzt in einer Senkung im Grundkörper
                    root = cyl_between(P + d_ * 0.25, P - d_ * 0.05, SOCKEL_R)
                    peg_ = cyl_between(P + d_ * 0.25, P - d_ * SOCKEL_H, SOCKEL_R) + stift(P + d_ * 0.25, P - d_ * p_out, r_pin)
                    hole = (cyl_between(P + d_ * 1.5, P - d_ * (SOCKEL_H + 0.3), SOCKEL_R + 0.15)
                            + cyl_between(P + d_ * 1.5, P - d_ * h_d, r_hole))
                    hole_tr = cyl_between(P - d_ * (SOCKEL_H + 0.4), P - d_ * h_d, r_hole)
                    # Wandreserve: Bohrung und Senkung, um 1,6 mm aufgedickt, dürfen keinen Hohlraum berühren
                    hole_fat = (cyl_between(P + d_ * 0.5, P - d_ * (SOCKEL_H + 0.3 + 1.6), SOCKEL_R + 0.15 + 1.6)
                                + cyl_between(P + d_ * 0.5, P - d_ * (h_d + 1.6), r_hole + 1.6))
                if name == 'Pfote': hole_tr = cyl_between(P + np.array([0, 0, 0.5]), P + np.array([0, 0, HOLE_D]), r_hole)
                if name == 'Pfote': hole_fat = cyl_between(P - np.array([0, 0, 3.3]), P + np.array([0, 0, HOLE_D + 1.6]), r_hole + 1.6)
                if (root ^ blob).volume() < (0.8 if name == 'Pfote' else 0.5) * root.volume(): grund['Fuß nicht im Teil'] += 1; continue
                if any(np.linalg.norm(np.asarray(P) - np.asarray(q_)) < (5.0 if name == "Innenohr" else 9.0) for q_ in pins): grund['zu nah'] += 1; continue
                if (hole_tr ^ base).volume() < 0.9 * hole_tr.volume(): grund['Bohrung nicht im Grundkörper'] += 1; continue
                if (hole_fat ^ side_cut[side]).volume() > 0.01: grund['Bohrung zu nah am Hohlraum'] += 1; continue
                if name == 'Innenohr':   # Bohrung im Ohr: rundum 0,8 mm Ohr, sonst bricht sie durch
                    wand = cyl_between(P - d_ * (SOCKEL_H + 0.4), P - d_ * (h_d + 0.8), r_hole + 0.8)
                    rest = wand - blob
                    if (rest ^ base).volume() < 0.97 * rest.volume(): grund['Ohr zu dünn'] += 1; continue
                pins.append(P); blob = blob + peg_; holes = holes + hole
            if name == 'Innenohr': stueck['Kopfkappe']['mesh'] = stueck['Kopfkappe']['mesh'] - holes
            if side == 'head': head_parts[B0] = head_parts[B0] - holes
            else: body_parts[B0] = body_parts[B0] - holes
            blob = clean(blob)
            # Drucklage: entlang der mittleren Normalen (liegt auf dem Rand), auch wenn die Aufsetzrichtung fest vorgegeben ist
            druck = mean_dir(blob)[0] if name == 'Kopfkappe' else d_
            stueck[nm] = {'mesh': blob, 'color': C.REGION_COLOR[keys[0]], 'd': d_, 'druck': druck, 'side': side,
                          'under': under, 'pins': [p.tolist() for p in pins]}
            print(f'Steckteil {nm:13s} {C.REGION_COLOR[keys[0]]:6s} {side:4s} Vol {blob.volume():7.0f} mm3  d {np.round(d_, 2)}  '
                  f'Hinterschnitt {under * 100:4.1f} %  Stifte {len(pins)}/{want}' + (f'  (Kandidaten {len(pts)}, verworfen: {dict(grund)})' if len(pins) < want else ''))
    # Grundkörper: nur das größte zusammenhängende Stück (Reste zwischen Taschen und Trennfläche wären lose Splitter)
    for parts_ in (head_parts, body_parts):
        comps = parts_[B0].decompose()
        parts_[B0] = max(comps, key=lambda c: c.volume())
        rest = sum(c.volume() for c in comps) - parts_[B0].volume()
        if rest > 0.5: print(f'lose Splitter entfernt: {rest:.1f} mm3')
    # ganzer Kopf / Körper = alle Farben (die gedruckte Farbhaut ist Material); Steckteile sind eigene Teile
    H_all = Manifold.batch_boolean(list(head_parts.values()), m3.OpType.Add)
    B_all = Manifold.batch_boolean(list(body_parts.values()), m3.OpType.Add)
    # die Union lässt an den Farbgrenzen Splitter ohne Volumen zurück: nur das eigentliche Teil behalten
    H_all = max(H_all.decompose(), key=lambda c: c.volume()); B_all = max(B_all.decompose(), key=lambda c: c.volume())
    for nm, st in stueck.items():
        other = H_all if st['side'] == 'head' else B_all
        print(f'Kollision {nm:13s}/Grundkörper [mm3]: {round((st["mesh"] ^ other).volume(), 3)}')
for nm, m in (('KOPF', H_all), ('KÖRPER', B_all), ('BRILLE', glasses), ('USB-KASSETTE', cr)):
    vols = sorted((round(c.volume(), 1) for c in m.decompose()), reverse=True)
    print(f'{nm}: Komponenten {len(vols)}  größte {vols[:4]}')
# Kollisionsprüfungen im Zusammenbau
print('Kollision Kassette/Körper  [mm3]:', round((cradle_w ^ B_all).volume(), 3))
print('Kollision Zapfen/Kopf      [mm3]:', round((peg ^ H_all).volume(), 3))
print('Kollision Brille/Kopf      [mm3]:', round((glasses.transform(LOC2WORLD) ^ H_all).volume(), 3))
# Überdeckung der Rastnasen (soll > 0: rastet)
print('Rastüberdeckung USB-Rastarm/Tunnel:', round(SH_Z1 + ARM_BUMP - TUN_H, 2), 'mm; Brillennase/Schacht:', round(W_BUMP - (C.PLUG_HH + SHAFT_W), 2),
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
             'cradle_l': dump(cr_l), 'cradle_r': dump(cr_r), 'cr2print_l': CR2PRINT_L, 'cr2print_r': CR2PRINT_R,
             'usb_pcb': (PCB_W, PCB_L, PCB_T, REC_OVH, ZP),
             'peg_center': PEG_C, 'channel': (B, T, CH_R),
             'shaft': (C.PLUG_HW + 0.15, C.PLUG_HH + SHAFT_W, C.PLUG_R + 0.15, 1.0, NB + 1.0),
             'socket': (PA + 0.2, PB + 0.2, PH + 0.4), 'peg_ab': (PA, PB), 'plate_n': C.PLATE_N,
             'z_cut': Z_CUT,
             'stuecke': {nm: {**{k: v for k, v in st.items() if k != 'mesh'}, 'mesh': dump(st['mesh']), 'd': np.asarray(st['d']).tolist()}
                         for nm, st in stueck.items()}}, open(OUT, 'wb'))
print('fertig', f'{time.time() - t0:.0f}s')
