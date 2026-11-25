"""SDF-Modell 'Milow': sitzender, getigerter Cartoon-Kater nach dem echten Milow (vier Druckfarben: Karamell, Schwarz, Beige, Weiß) mit Display-Sonnenbrille.
Koordinaten (mm, real): x = rechts (Betrachter), y = nach hinten (Kater schaut nach -y), z = oben.
- Katze in Design-Koordinaten, Skalierung S.
- Kopf ist gegenüber dem Körper geneigt/gedreht (lebendiger); alles Kopf-bezogene wird in
  Kopf-Lokalkoordinaten ausgewertet.
- Brille + Display in echten Millimetern (Kopf-lokal).
"""
import numpy as np

S = 0.741                 # Skalierung Katze (Design -> real), 5 % kleiner als v1

# ---------------------------------------------------------------- Primitive
def smin(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1 - h) + a * h - k * h * (1 - h)

def smax(a, b, k):
    return -smin(-a, -b, k)

def ell(p, c, r):
    c = np.asarray(c, np.float32); r = np.asarray(r, np.float32)
    q = (p - c) / r
    k0 = np.linalg.norm(q, axis=-1)
    k1 = np.linalg.norm(q / r, axis=-1)
    return k0 * (k0 - 1.0) / np.maximum(k1, 1e-6)

def sph(p, c, r):
    return np.linalg.norm(p - np.asarray(c, np.float32), axis=-1) - r

def cone_seg(p, a, b, ra, rb):
    a = np.asarray(a, np.float32); b = np.asarray(b, np.float32)
    pa = p - a; ba = b - a
    h = np.clip((pa @ ba) / (ba @ ba), 0, 1)
    return np.linalg.norm(pa - h[:, None] * ba, axis=-1) - (ra + (rb - ra) * h)

def chain(p, pts, radii, k=0.0):
    d = None
    for i in range(len(pts) - 1):
        di = cone_seg(p, pts[i], pts[i + 1], radii[i], radii[i + 1])
        d = di if d is None else smin(d, di, k)
    return d

def chain_param(p, pts):
    pts = np.asarray(pts, np.float32)
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    cum = np.concatenate([[0], np.cumsum(seg)]); L = cum[-1]
    best = np.full(len(p), 1e9, np.float32); tbest = np.zeros(len(p), np.float32)
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]; ba = b - a
        h = np.clip(((p - a) @ ba) / (ba @ ba), 0, 1)
        d = np.linalg.norm(p - a - h[:, None] * ba, axis=-1)
        m = d < best
        best[m] = d[m]; tbest[m] = (cum[i] + h[m] * seg[i]) / L
    return tbest

def sstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)

def superell2(u, v, a, b, n=3.0):
    s = (np.abs(u / a) ** n + np.abs(v / b) ** n) ** (1.0 / n)
    return (s - 1.0) * np.minimum(a, b)

def rrect2(u, v, hw, hh, r):
    qx = np.abs(u) - (hw - r); qy = np.abs(v) - (hh - r)
    return np.sqrt(np.maximum(qx, 0) ** 2 + np.maximum(qy, 0) ** 2) + np.minimum(np.maximum(qx, qy), 0) - r

def round_extrude(d2, dn, rr):
    q1 = np.maximum(d2 + rr, 0); q2 = np.maximum(dn + rr, 0)
    return np.sqrt(q1 * q1 + q2 * q2) + np.minimum(np.maximum(d2 + rr, dn + rr), 0) - rr

# ---------------------------------------------------------------- Kopfpose
PIV0 = np.array([0.0, -4.0, 88.0])          # Drehpunkt (Hals), Design
HEAD_ROLL = np.radians(6.0)                 # Kopf schief gelegt
HEAD_YAW = np.radians(-9.0)                 # leicht zur Seite gedreht
_cr, _sr = np.cos(HEAD_ROLL), np.sin(HEAD_ROLL)
_cy, _sy = np.cos(HEAD_YAW), np.sin(HEAD_YAW)
RY = np.array([[_cr, 0, _sr], [0, 1, 0], [-_sr, 0, _cr]])
RZ = np.array([[_cy, -_sy, 0], [_sy, _cy, 0], [0, 0, 1]])
HEAD_R = (RZ @ RY).astype(np.float32)       # lokal -> welt (Spaltenvektoren)

def to_head(q):
    """Welt (Design) -> Kopf-lokal (Design)."""
    return ((q - PIV0) @ HEAD_R + PIV0).astype(np.float32)

def head_to_world_matrix():
    """4x3 Matrix für reale mm: welt = R (lokal - piv) + piv."""
    piv = PIV0 * S
    t = piv - HEAD_R @ piv
    return np.hstack([HEAD_R, t[:, None]])

# ================================================================ Katze (Design-Koordinaten)
HEAD_C0 = (0.0, -6.0, 122.0); HEAD_R0 = (42.0, 35.5, 36.0)
# Schwanz liegt flach neben den Füßen; die Spitze biegt sich nur wenig hoch (bleibt unter MISCH_H, ganz im AMS-Bereich)
TAIL_PTS0 = [(13, 29, 6.5), (27, 29, 6.5), (40, 14, 6.5), (45, -6, 6.5), (42, -26, 7.0), (35, -39, 8.0),
             (29, -46, 12.0), (29, -47, 18.0), (33, -45, 22.5)]
TAIL_R0 = [7.5, 7.2, 7.0, 6.6, 6.1, 5.7, 5.4, 5.2, 5.0]

def head0(qh):
    head = ell(qh, HEAD_C0, HEAD_R0)
    face = ell(qh, (0, -17, 127), (43, 26, 34))
    return smin(head, face, 8)

EARS0 = {-1: ((-25, -2, 147), (-32, -2, 175)), 1: ((25, -3, 146), (40, -9, 166))}   # rechtes Ohr keck abgeknickt

def parts0(q, qh):
    P = {}
    base = ell(q, (0, 4, 30), (39, 33, 40))
    chest = ell(q, (0, -3, 64), (28, 24, 28))
    belly = ell(q, (0, -9, 36), (31, 27, 27))           # rundlicher Bauch
    torso = smin(smin(base, chest, 10), belly, 8)
    for sx in (-1, 1):
        torso = smin(torso, ell(q, (sx * 25, 10, 22), (15, 24, 20)), 6)
    P['torso'] = torso
    P['feet'] = np.minimum(ell(q, (-24, -23, 5.5), (10, 14, 6.5)), ell(q, (24, -21, 5.5), (10, 14, 6.5)))
    P['legs'] = np.minimum(cone_seg(q, (-12, -19, 58), (-13.5, -27, 10), 8.5, 8.0),
                           cone_seg(q, (12, -19, 58), (12.0, -24, 10), 8.5, 8.0))
    P['paws'] = np.minimum(ell(q, (-13.5, -32, 6.5), (10, 12.5, 7.5)), ell(q, (12.0, -28, 6.5), (10, 12.5, 7.5)))
    P['jowls'] = np.minimum(ell(qh, (-13, -34, 100), (15.5, 11, 11.5)), ell(qh, (13, -34, 100.5), (15.5, 11, 11.5)))
    P['chin'] = ell(qh, (0, -31, 92), (11, 9, 7))
    P['nose'] = nose0(qh)
    ears = None
    for sx in (-1, 1):
        a, b = EARS0[sx]
        qq = qh.copy(); qq[:, 1] = (qq[:, 1] - a[1]) * 1.9 + a[1]
        bb = (b[0], a[1] + (b[1] - a[1]) * 1.9, b[2])
        e = cone_seg(qq, a, bb, 13.0, 2.2) / 1.9
        ears = e if ears is None else np.minimum(ears, e)
    P['ears'] = ears
    P['tail'] = chain(q, TAIL_PTS0, TAIL_R0, k=2.0)
    # Zehen-Rillen (werden abgezogen)
    g = None
    for cx, cy, top, bot in [(-13.5, -32, (-44.0, 12.0), (-44.5, 1.5)), (12.0, -28, (-40.0, 12.0), (-40.5, 1.5)),
                             (-24, -23, (-36.5, 10.5), (-37.5, 1.5)), (24, -21, (-34.5, 10.5), (-35.5, 1.5))]:
        for dx in (-3.4, 3.4):
            gi = cone_seg(q, (cx + dx, top[0] + 1.5, top[1]), (cx + dx, bot[0], bot[1]), 1.0, 1.0)
            g = gi if g is None else np.minimum(g, gi)
    P['grooves'] = g
    return P

COMIC = True           # Comic-Look: Streifen nur an Seiten und Rücken, keine Brust-„Halsketten“
STRIPE_WMUL = 2.0      # globaler Breitenfaktor der Tigerstreifen (echter Milow: breit, fast schwarzer Rücken)
KOPF_LO = 1.08
RUMPF_LO = 0.85        # ab welchem Winkel (0 = Bauchmitte) die Rumpfstreifen beginnen
# 14 Rumpfstreifen je Seite (Höhe z, Breite) - 40 % mehr als zuvor, dafür etwas schmaler
RUMPF_STREIFEN = [(7, 2.2), (13, 2.4), (19, 2.6), (25, 2.7), (31, 2.8), (37, 2.8), (43, 2.8), (49, 2.7), (55, 2.7),
                  (61, 2.6), (67, 2.5), (73, 2.4), (79, 2.2), (85, 1.9)]

def tiger(along, across, c, w, lo, hi, taper_lo=0.35, taper_hi=0.35, seed=0.0):
    """Organischer Tigerstreifen: verläuft entlang 'along' (Winkel/Länge), Mittellinie c(along) in 'across'.
    Breite schwillt in der Mitte an und läuft an beiden Enden spitz aus."""
    t = (along - lo) / (hi - lo)
    env = sstep(0.0, taper_lo, t) * (1 - sstep(1 - taper_hi, 1.0, t))
    env = env * (0.75 + 0.25 * np.sin(t * 9.0 + seed))          # leicht unregelmäßige Breite
    return np.abs(across - c) - w * STRIPE_WMUL * env + (1 - env) * 0.6

def body_stripes0(q):
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    d = np.full(len(q), 1e3, np.float32)
    phi = np.arctan2(np.abs(x), -(y - 4.0))           # 0 = vorne (Bauch), pi = Rücken
    side = np.sign(x) + (x == 0)
    # Rumpf: 6 Streifen je Seite (vorher 5), laufen Richtung Bauch spitz aus, wellig
    for i, (zi, w) in enumerate(RUMPF_STREIFEN):
        seed = i * 1.7 + (side > 0) * 0.9
        c = zi + 2.6 * np.sin(phi * 2.6 + seed) + 1.2 * np.sin(phi * 6.1 + 2 * seed)
        lo = RUMPF_LO + 0.12 * np.sin(seed * 3.1)         # Startwinkel variiert (natürlicher)
        if zi >= 58 and not COMIC:                        # Oberkörper: Streifen greifen weiter nach vorn
            lo = 0.45 + 0.1 * np.sin(seed * 2.3)
        d = np.minimum(d, tiger(phi, z, c, w, lo, np.pi + 0.35, 0.45, 0.05, seed))
    # Brust: 3 V-förmige 'Tabby-Halsketten', in der Mitte offen, Enden spitz
    for zc, w, sd in (() if COMIC else ((68.0, 2.1, 2.9), (74.5, 2.1, 0.5), (81.0, 1.9, 1.7))):
        front = sstep(-14, -22, y)                         # nur auf der Vorderseite
        st = tiger(np.abs(x), z, zc + 0.42 * np.abs(x) + 0.8 * np.sin(np.abs(x) * 0.6 + sd), w, 2.5, 19.0, 0.35, 0.35, sd)
        d = np.minimum(d, st + (1 - front) * 5)
    # Keulen: 2 gebogene, spitz auslaufende Striche je Seite
    for sx in (-1, 1):
        ang = np.arctan2(z - 20, -(y - 12))               # Winkel um Keulenmitte (Seitenansicht)
        rr = np.sqrt((y - 12) ** 2 + (z - 20) ** 2)
        sidem = sstep(14, 22, sx * x)
        for R, a0, a1, w, sd in [(5.5, 0.3, 2.3, 1.7, 2.2), (10.5, 0.2, 2.3, 2.0, 0.4), (15.5, 0.3, 2.2, 2.1, 1.3), (20.5, 0.5, 2.0, 2.2, 2.7)]:
            st = tiger(ang, rr, R + 1.2 * np.sin(ang * 3 + sd), w, a0, a1, 0.4, 0.4, sd)
            d = np.minimum(d, st + (1 - sidem) * 5)
    # Vorderbeine: 3 kurze, spitz auslaufende Striche außen (keine geraden Ringe)
    for sx in (-1, 1):
        lx = sx * x - 12.0
        legang = np.arctan2(lx, -(y + 21))                # 0 = vorne am Bein, + = außen
        for zi, sd in ((21, 0.3), (32, 1.1), (43, 2.4)):
            c = zi + 1.5 * np.sin(legang * 2 + sd)
            st = tiger(legang, z, c, 1.9, 0.15, 2.4, 0.5, 0.3, sd)
            d = np.minimum(d, st + (1 - sstep(8, 12, sx * x)) * 5)
    # Schwanz: 11 Ringe, wellig
    t = chain_param(q, TAIL_PTS0)
    ring = np.abs(((t * 11.0 + 0.04 * np.sin(x * 0.5)) % 1.0) - 0.5) * (1.0 / 11.0) * 95.0 - 1.6 * STRIPE_WMUL
    near_tail = chain(q, TAIL_PTS0, [r + 3 for r in TAIL_R0])
    d = np.minimum(d, np.maximum(ring, near_tail))
    d = np.minimum(d, sph(q, TAIL_PTS0[-1], 6.5))
    return d

# ---------------------------------------------------------------- Comic-Streifen (Schwarz auf Karamell)
# Wenige, kräftige, symmetrische Formen mit spitzen Enden, alle innerhalb der Schwarz-Bänder (Druckzeit):
# Flanken-Hiebe, Bögen um die Keulen, Ringe am Schwanz, Wangenstriche, zwei Streifen am Hinterkopf.
# Breiten = halbe Breite in Design-Einheiten.
def strich(along, across, c, w, lo, hi, t_lo=0.3, t_hi=0.3):
    t = (along - lo) / (hi - lo)
    env = sstep(0.0, t_lo, t) * (1 - sstep(1 - t_hi, 1.0, t))
    return np.abs(across - c) - w * env + (1 - env) * 0.8

def comic_streifen0(q, qh):
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    d = np.full(len(q), 1e3, np.float32)
    phi = np.arctan2(np.abs(x), -(y - 4.0))                  # 0 = vorne, pi = Rücken
    # Flanken-Hiebe: vom Rücken schräg nach vorn-unten (Band 28-46 mm)
    for ztop, w in ((59.5, 3.2), (50.5, 3.0)):
        c = ztop - 5.5 * (np.pi - phi)
        d = np.minimum(d, strich(phi, z, c, w, 1.0, np.pi - 0.16, 0.5, 0.1))
    # Keulen: zwei Bögen um den Oberschenkel
    for sx in (-1, 1):
        ang = np.arctan2(z - 20, -(y - 12))
        rr = np.sqrt((y - 12) ** 2 + (z - 20) ** 2)
        side = sstep(14, 22, sx * x)
        for R, w in ((7.5, 3.0), (15.0, 3.4)):
            d = np.minimum(d, strich(ang, rr, R, w, 0.15, 2.5, 0.3, 0.3) + (1 - side) * 5)
    # Schwanz: fünf breite Ringe, Ansatz und Spitze schwarz
    t = chain_param(q, TAIL_PTS0)
    ring = np.abs(((t * 5.0 + 0.3) % 1.0) - 0.5) * (95.0 / 5.0) - 3.6
    ring = ring + (1 - sstep(0.12, 0.18, t)) * 5
    near_tail = chain(q, TAIL_PTS0, [r + 3 for r in TAIL_R0])
    d = np.minimum(d, np.maximum(ring, near_tail))
    # Rückenstreifen (Milows Markenzeichen): kurz und gerade auf der Wirbelsäule, spitz auslaufend (Band 28-46 mm)
    back = sstep(np.pi - 0.55, np.pi - 0.35, phi)
    d = np.minimum(d, strich(z, x, 0.0, 3.6, 37.0, 63.0, 0.3, 0.3) + (1 - back) * 6)
    # Kopf: Hinterkopf - zwei Streifen um den Hinterkopf (Band 28-46 mm)
    xh, yh, zh = qh[:, 0], qh[:, 1], qh[:, 2]
    phih = np.arctan2(np.abs(xh), -(yh - HEAD_C0[1]))
    for zi, w in ((127.0, 2.9), (136.5, 2.7)):
        d = np.minimum(d, strich(phih, zh, zi + 2.0 * (phih - 2.4), w, 1.7, np.pi + 0.05, 0.45, 0.02))
    # Wangen: zwei schräge Striche hinter der Schnauze, steigen nach hinten an
    for zi, w in ((100.5, 3.0), (109.0, 2.8)):
        c = zi + 4.0 * (phih - 1.0)
        d = np.minimum(d, strich(phih, zh, c, w, 0.95, 2.3, 0.25, 0.5))
    return d

# Rückenstreifen (wie bei Milow): ein schwarzer Streifen genau auf der Wirbelsäule - am Kopf schmal, über dem Rücken
# breit, zum Schwanz hin wieder schmal, dann oben auf dem Schwanz entlang.
SPINE_Z = [10, 16, 24, 34, 46, 56, 66, 76, 84, 92, 97]             # Höhe am Rücken (Design)
SPINE_W = [4.4, 6.0, 8.6, 11.8, 13.8, 13.8, 12.0, 8.8, 6.0, 4.4, 3.6]  # halbe Breite
# Lendenbereich -> Schwanzansatz -> oben auf dem Schwanz (auf die Oberfläche projiziert, siehe _spine_tail_pts)
SPINE_TAIL_GUESS = [(0, 36, 14), (6, 35, 13), (12, 31, 14), (27, 29, 13.7), (40, 14, 13.5), (45, -6, 13.1), (42, -26, 13.1), (35, -39, 14.2)]
SPINE_TAIL_W = [3.6, 3.4, 3.2, 2.9, 2.6, 2.3, 2.0, 1.6]
_SPINE_TAIL = None

def _spine_tail_pts():
    """Leitpunkte des Schwanzstücks auf die Körperoberfläche ziehen (einmalig, Newton-Schritte entlang des Gradienten)."""
    global _SPINE_TAIL
    if _SPINE_TAIL is None:
        p = np.asarray(SPINE_TAIL_GUESS, np.float32) * S
        e = 0.05
        for _ in range(10):
            d = body(p)
            g = np.stack([(body(p + np.array(v, np.float32) * e) - d) / e for v in np.eye(3)], 1)
            p = p - (d / np.maximum((g * g).sum(1), 1e-6))[:, None] * g
        _SPINE_TAIL = (p / S).astype(np.float32)
    return _SPINE_TAIL

def spine0(q, qh):
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    # Rumpf: Band um die Mittellinie des Rückens; zum Hals hin in Kopf-Koordinaten (Kopf ist geneigt/gedreht),
    # damit der Streifen an der Trennfläche nahtlos in den Kopf übergeht
    b = sstep(68.0, 86.0, z)
    xe = x * (1 - b) + qh[:, 0] * b
    phi = np.arctan2(np.abs(x), -(y - 4.0))
    back = sstep(np.pi - 1.05, np.pi - 0.75, phi)
    w = np.interp(z, SPINE_Z, SPINE_W) * (1 + 0.10 * np.sin(z * 0.31))
    c = 0.8 * np.sin(z * 0.17)
    d = np.abs(xe - c) - w * (0.92 + 0.08 * np.sin(z * 0.9))
    d = d + (1 - back) * 6 + np.maximum(SPINE_Z[0] - z, 0) * 2 + np.maximum(z - SPINE_Z[-1], 0) * 2
    # Kopf: schmal, vom Scheitel (hinter dem mittleren Stirnstreifen) über den Hinterkopf bis zum Hals
    xh, yh, zh = qh[:, 0], qh[:, 1], qh[:, 2]
    th = np.arctan2(yh - HEAD_C0[1], zh - HEAD_C0[2])                 # 0 = Scheitel, pi/2 = Hinterkopf
    wh = np.interp(th, [0.2, 0.6, 1.5, 2.5], [2.2, 2.8, 3.0, 3.3])
    dh = np.abs(xh - 0.5 * np.sin(th * 3.0)) - wh
    dh = dh + np.maximum(0.25 - th, 0) * 30 + np.maximum(th - 2.6, 0) * 30
    d = np.minimum(d, dh)
    # Lende -> Schwanz: Röhre um die Leitlinie auf der Oberfläche, Breite nimmt zur Schwanzspitze ab
    pts = _spine_tail_pts()
    dt = np.full(len(q), 1e3, np.float32)
    for i in range(len(pts) - 1):
        a, bb = pts[i], pts[i + 1]; ba = bb - a
        h = np.clip(((q - a) @ ba) / (ba @ ba), 0, 1)
        r = SPINE_TAIL_W[i] + (SPINE_TAIL_W[i + 1] - SPINE_TAIL_W[i]) * h
        dt = np.minimum(dt, np.linalg.norm(q - a - h[:, None] * ba, axis=-1) - r)
    return np.minimum(d, dt)

KOPF_WMUL = 1.2   # Kopfstreifen breiter als am Rumpf: Milows Stirn und Kopfseiten sind kräftig gezeichnet

def head_stripes0(qh):
    x, y, z = qh[:, 0], qh[:, 1], qh[:, 2]
    d = np.full(len(qh), 1e3, np.float32)
    # Stirn/Scheitel: 3 Garfield-Streifen + 4 kürzere seitlich
    for xi, w, ln, sd in [(-9, 2.7, 30, 0.2), (0, 3.0, 34, 1.0), (9, 2.7, 30, 1.9), (-17, 2.0, 18, 2.6), (17, 2.0, 18, 3.3),
                          (-24, 1.6, 12, 4.1), (24, 1.6, 12, 4.7)]:
        c = xi * (1 + 0.004 * (y + 30)) + 1.2 * np.sin(y * 0.18 + sd)
        st = tiger(y, x, c, w * KOPF_WMUL, -31, -31 + ln, 0.12, 0.6, sd)      # von der Stirn nach hinten über den Scheitel
        d = np.minimum(d, st + (1 - sstep(145, 150, z)) * 5)
    # Hinterkopf / Kopfseiten: 7 Streifen je Seite, laufen nach vorne spitz aus
    phih = np.arctan2(np.abs(x), -(y - HEAD_C0[1]))
    headmask = sstep(94, 102, z)
    sideh = np.sign(x) + (x == 0)
    for i, (zi, w) in enumerate([(100, 1.9), (107, 2.1), (114, 2.2), (121, 2.3), (128, 2.2), (135, 2.1), (142, 1.9)]):
        sd = i * 2.1 + (sideh > 0) * 0.7
        c = zi + 2.0 * np.sin(phih * 3.0 + sd) + 0.8 * np.sin(phih * 7 + sd)
        st = tiger(phih, z, c, w * KOPF_WMUL, KOPF_LO + 0.1 * np.sin(sd), np.pi + 0.3, 0.5, 0.05, sd)
        d = np.minimum(d, st + (1 - headmask) * 5)
    return d

def nose0(qh):
    """Kleine, abgerundete Dreiecksnase (Spitze nach unten)."""
    d = smin(ell(qh, (-1.9, -45.0, 110.3), (3.4, 2.9, 2.4)), ell(qh, (1.9, -45.0, 110.3), (3.4, 2.9, 2.4)), 2.5)
    return smin(d, ell(qh, (0, -45.2, 107.6), (2.2, 2.5, 2.0)), 2.5)

def _face0(qh):
    j = np.minimum(ell(qh, (-13, -34, 100), (15.5, 11, 11.5)), ell(qh, (13, -34, 100.5), (15.5, 11, 11.5)))
    d = smin(head0(qh), j, 4)
    d = smin(d, ell(qh, (0, -31, 92), (11, 9, 7)), 4)
    return smin(d, nose0(qh), 1.2)

def _project(pts_xz, inset=0.15):
    """Projiziert (x,z)-Punkte entlang y auf die Gesichtsoberfläche (Design, Kopf-lokal)."""
    out = []
    ys = np.linspace(-60, -5, 2201).astype(np.float32)
    for x, z in pts_xz:
        pp = np.stack([np.full_like(ys, x), ys, np.full_like(ys, z)], 1)
        i = np.argmax(_face0(pp) < 0)
        out.append((x, float(ys[i]) + inset, z))
    return out

_MOUTH = None
def _mouth_curves():
    global _MOUTH
    if _MOUTH is None:
        cur = []
        # Philtrum: kurzer Strich von der Nase nach unten
        cur.append((_project([(0, 105.6), (0, 104.0), (0, 102.4)]), [1.0, 1.0, 1.0]))
        # stark geschwungenes 'ω'
        for sx in (-1, 1):
            t = np.linspace(np.pi, 2 * np.pi, 9)
            xz = [(sx * (3.6 + 3.6 * np.cos(tt)), 102.4 + 3.4 * np.sin(tt)) for tt in t]
            xz.append((sx * 7.9, 103.2))                       # Mundwinkel leicht hochgezogen
            cur.append((_project(xz), [1.0] * 9 + [0.8]))
        # Schnurrhaare: 3 je Seite, fächerförmig, leicht gebogen, zur Spitze dünner
        for sx in (-1, 1):
            for z0, z1, bend in [(104.5, 109.5, 1.2), (101.5, 102.5, 0.8), (98.5, 94.5, 0.6)]:
                xz = []
                for k in range(8):
                    tt = k / 7
                    x = sx * (10.5 + 15.0 * tt)
                    z = z0 + (z1 - z0) * tt + bend * np.sin(np.pi * tt)
                    xz.append((x, z))
                cur.append((_project(xz), list(np.linspace(0.85, 0.45, 8))))
        _MOUTH = cur
    return _MOUTH

def mouth_only0(qh):
    """nur Philtrum und Mundlinie (ohne Schnurrhaare)"""
    d = None
    for pts, radii in _mouth_curves()[:3]:
        di = chain(qh, pts, radii)
        d = di if d is None else np.minimum(d, di)
    return d

_DOTS = None
def _whisker_dots():
    """drei Reihen dunkler Punkte je Schnurrhaarpolster (Ansätze der Schnurrhaare), auf die Oberfläche projiziert"""
    global _DOTS
    if _DOTS is None:
        _DOTS = []
        for sx in (-1, 1):
            xz = []
            for row, (z0, n) in enumerate(((104.4, 3), (101.9, 4), (99.4, 3))):
                for k in range(n):
                    xz.append((sx * (9.4 + 3.1 * k + 1.2 * row), z0 - 0.4 * k))
            _DOTS.append(_project(xz, inset=0.35))
    return _DOTS

def mouth0(qh):
    d = None
    for pts, radii in _mouth_curves():
        di = chain(qh, pts, radii)
        d = di if d is None else np.minimum(d, di)
    return d

# ================================================================ Brille / Display (echte mm, Kopf-lokal)
DISP_W, DISP_H = 44.50, 24.55   # Waveshare ESP32-C6-Touch-LCD-1.47 (quer eingebaut)
DISP_R = 5.75
DISP_BODY = 6.6           # Glasfront bis Platinenrückseite
STANDOFF = 4.0            # M2-Messingbolzen
HOLE_U, HOLE_W = 19.5, 8.7      # Bolzenpositionen 39 x 17,4 mm (Langlöcher in w: ±0,5 mm, deckt 16,4…18,4 ab)
DISP_Z = 99.0             # Displaymitte (Kopf-lokal, Höhe)
FRAME_T = 3.0             # Dicke Brillenrahmen (vorne)
PLATE_T = 2.5             # Rückplatte (Schraubplatte)
N_PCB = 1.0 + DISP_BODY   # Display-Front sitzt 1 mm hinter Rahmenfront
N_PLATE = N_PCB + STANDOFF          # Vorderseite Rückplatte
N_BACK = N_PLATE + PLATE_T          # Ende Brillenteil
PLUG_HW, PLUG_HH, PLUG_R = DISP_W / 2 + 2.2, DISP_H / 2 + 2.0, DISP_R + 2.0

def head_real_noplate(ph):
    return head0(ph / S) * S

def _find_front():
    ys = np.linspace(-60, 0, 6001).astype(np.float32)
    pp = np.stack([np.zeros_like(ys), ys, np.full_like(ys, DISP_Z)], 1)
    return float(ys[np.argmax(head_real_noplate(pp) < 0)])
FACE_FRONT = _find_front()
FRAME_FRONT = FACE_FRONT - 2.2

def to_local(ph):
    """Kopf-lokal real -> (u quer, w hoch, n nach hinten ab Rahmenfront)."""
    return ph[:, 0], ph[:, 2] - DISP_Z, ph[:, 1] - FRAME_FRONT

def local_to_head(u, w, n):
    return np.stack([u, FRAME_FRONT + n, DISP_Z + w], -1)

def lens2d(u, w):
    """Glaskontur: runde 'Stevie'-Gläser, eng ums Display (wenig Schwarz seitlich)."""
    d = None
    for sx in (-1, 1):
        uu = u - sx * 13.5
        v = w + 0.3
        a = 14.6 + 0.6 * np.clip(-v / 14.0, -1, 1) * np.clip(sx * uu / 8.0, 0, 1)
        di = superell2(uu, v, a, 14.6, 2.4)
        d = di if d is None else np.minimum(d, di)
    return np.minimum(d, rrect2(u, w, DISP_W / 2 + 2.3, DISP_H / 2 + 2.1, DISP_R + 2.1))

PLATE_N = FRAME_T + 0.2
# Kasten hinter der Brille (Kopfmaterial, Wand um den Steckschacht) und schwarze Manschette der Steckbrille: Die
# Manschette gleitet beim Einstecken über den Kasten und endet am Gesicht. So ist die ganze Brille schwarz, auch dort,
# wo das Gesicht weit hinter der Brillenfront liegt (oben und seitlich bis 22 mm).
VISOR_A, VISOR_B, VISOR_N = 28.5, 17.5, 4.0
SK_LUFT, SK_T = 0.2, 1.2        # Luft zwischen Kasten und Manschette, Wanddicke der Manschette
PLATE_TIEF = 25.0               # Kasten reicht bis n = 25 mm in den Kopf

def plate2d(u, w, off=0.0):
    return superell2(u, w, VISOR_A + off, VISOR_B + off, VISOR_N)

def visor2d(u, w):
    """Außenkontur der Brille (Front und Manschette)"""
    return plate2d(u, w, SK_LUFT + SK_T)

def head_real(ph):
    d = head_real_noplate(ph)
    u, w, n = to_local(ph)
    # Platte hinter der Brille: genug Wand (>= 1,6 mm) rund um den Steckschacht. Kleiner Übergang zum Gesicht,
    # damit die Manschette fast bis an die Haut reicht
    plate = round_extrude(plate2d(u, w), np.maximum(PLATE_N - n, n - PLATE_TIEF), 1.0)
    return smin(d, plate, 2.5)

TEMPLE_A0, TEMPLE_A1 = np.radians(42.0), np.radians(118.0)

def temple_band(ph):
    """Grundriss der Bügelbänder (ohne Begrenzung auf die Kopfoberfläche)"""
    x, y, z = ph[:, 0], ph[:, 1], ph[:, 2]
    a = np.arctan2(np.abs(x), -(y + 6.0 * S))
    t = np.clip((a - TEMPLE_A0) / (TEMPLE_A1 - TEMPLE_A0), 0, 1)
    zc = DISP_Z + 0.5 + 2.5 * t
    h = 10.0 - 3.5 * t
    dz = np.abs(z - zc) - h
    da = np.maximum(TEMPLE_A0 - a, a - TEMPLE_A1) * 30.0
    # erst hinter der Manschette (wie das Scharnier einer echten Brille): nicht auf dem Kasten um den Steckschacht
    u, w, n = to_local(ph)
    da = np.maximum(da, 0.4 - visor2d(u, w))
    return round_extrude(dz, da, 3.0)

def temples(ph, headd):
    """Breite Blindenbrillen-Bügel: flache Bänder auf der Kopfoberfläche (schwarze Steckteile 'Buegel')."""
    band = temple_band(ph)
    shell = np.maximum(headd - 2.0, -headd - 1.0)
    return smax(band, shell, 0.6)

def glasses_sdf(ph):
    """Abnehmbares Brillenteil (nur für Vorschau; Druckteil wird exakt mit manifold gebaut)."""
    u, w, n = to_local(ph)
    frame = round_extrude(visor2d(u, w), np.maximum(-n, n - FRAME_T), 0.8)
    plug = np.maximum(rrect2(u, w, PLUG_HW, PLUG_HH, PLUG_R), np.maximum(FRAME_T - 0.5 - n, n - N_BACK))
    ring = np.maximum(visor2d(u, w), -plate2d(u, w, SK_LUFT))
    manschette = np.maximum(np.maximum(ring, np.maximum(FRAME_T - 0.5 - n, n - PLATE_TIEF)), -head_real(ph) - 0.2)
    return np.minimum(np.minimum(frame, plug), manschette)

# ================================================================ Zusammensetzen (real)
def body_parts(p):
    q = (p / S).astype(np.float32)
    qh = to_head(q)
    ph = qh * S
    P0 = parts0(q, qh)
    P = {k: v * S for k, v in P0.items()}
    P['head'] = head_real(ph)
    P['temples'] = temples(ph, P['head'])
    P['_q'] = q; P['_qh'] = qh; P['_ph'] = ph; P['_P0'] = P0
    return P

def body(p, P=None):
    if P is None:
        P = body_parts(p)
    k = S
    d = P['torso']
    d = smin(d, P['legs'], 5 * k)
    d = smin(d, P['paws'], 3 * k)
    d = smin(d, P['feet'], 4 * k)
    d = smin(d, P['head'], 9 * k)
    d = smin(d, P['jowls'], 4 * k)
    d = smin(d, P['chin'], 4 * k)
    d = smin(d, P['nose'], 1.2)
    d = smin(d, P['ears'], 5 * k)
    d = smin(d, P['tail'], 3 * k)
    d = smin(d, P['temples'], 0.6)
    d = smax(d, -P['grooves'], 0.4)
    # Aussparung für den Brillenrahmen (Brille sitzt in einer flachen Mulde)
    u, w, n = to_local(P['_ph'])
    recess = np.maximum(visor2d(u, w) - 0.3, n - PLATE_N)
    d = np.maximum(d, -recess)
    d = smax(d, -p[:, 2], 0.5)
    return d

# Fellrand: feines, unregelmäßiges Ausfransen aller Farbgrenzen (wie Haarbüschel), damit die Flächen weich
# ineinander übergehen statt mit glatten Kanten. Summe schräger Wellen, Amplitude ~±1 (Design-Einheiten).
_FELL_K = np.array([[0.93, 0.31, 0.19], [-0.42, 0.88, 0.22], [0.17, -0.35, 0.92], [0.71, 0.66, -0.24],
                    [-0.58, -0.21, 0.79], [0.26, 0.83, 0.49]], np.float32)
_FELL_F = np.array([1.15, 1.37, 0.97, 1.61, 1.29, 1.83], np.float32)
def fell(q, amp=0.8):
    ph = (q @ _FELL_K.T) * _FELL_F + np.arange(6, dtype=np.float32) * 1.7
    return amp * np.sin(ph).sum(1) / 2.2

# ---------------------------------------------------------------- Druckzeit: Farben nur in wenigen Höhenbändern
# Kopf und Körper liegen nebeneinander auf der Druckplatte. Druckhöhe = z (Körper) bzw. z - DRUCK_SCHNITT (Kopf, der
# um die Schnitthöhe versetzt gedruckt wird). Jede Farbe in einer Schicht kostet einen Farbwechsel (~1,5 min).
# Grundfarbe und Kern Karamell. Schwarz steckt in 0-20 mm ohnehin (Brille, USB-Klappe, Mund/Nase bis 22 mm) und in
# 28-46 mm (Brillenbügel am Kopf): nur dort liegen auch die (wenigen) schwarzen Streifen. Weiß: Pfoten und Kinn
# (unten) und der Kragen im LATZ_BAND (Innenohren in Fellfarbe). Schichten ohne Schwarz und Weiß sind rein karamell.
# Prüfen: farbwechsel.py (Schätzung) und bambu/build_all.sh (echter Slicer).
DRUCK_SCHNITT = 61.5
SCHWARZ_BAENDER = [(0.0, 23.5), (28.0, 46.0)]
LATZ_BAND = (50.0, 62.0)
FELL_AMP = 0.0            # Comic-Look: glatte Farbgrenzen (0.8 = fellartig ausgefranst)

def druckhoehe(p):
    z = p[:, 2]
    return np.where(z < DRUCK_SCHNITT, z, z - DRUCK_SCHNITT)

def im_band(zp, bands):
    """> 0 innerhalb eines Bandes (Abstand zum nächsten Rand in mm), < 0 außerhalb"""
    d = np.full(len(zp), -1e3, np.float32)
    for a, b in bands:
        d = np.maximum(d, np.minimum(zp - a, b - zp))
    return d

# ---------------------------------------------------------------- Einleger (große einfarbige Steckteile)
# Grundkörper und Kopf dunkelbraun; Farbflächen sind eigene Teile, die in Taschen eingeklipst werden (build3.py).
# Aufteilung nach Fotos des echten Milow: schwarze Rückendecke mit Tigerzacken an den Flanken, schwarze Kopfkappe
# (Hinterkopf, Scheitel, Ohren, Brillenbügel, drei Stirnstreifen), weiße Blässe (Kehle, Brust, Bauch), weißes
# Kinn mit heller Schnauze, weiße Pfoten, Nase und Innenohren beige.
EINLEGER = True

def einleger_regionen(p, P):
    q, qh = P['_q'], P['_qh']
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    phi = np.arctan2(np.abs(x), -(y - 4.0))                    # 0 = vorne, pi = Rücken
    hinten = np.pi - phi                                       # 0 = Wirbelsäule
    R = {}
    # Rückendecke: breiter Kern über den Rücken (Nacken bis Schwanzansatz) ...
    w = 0.74 + 0.12 * np.sin(z * 0.11) + 0.09 * np.sin(z * 0.53 + (x > 0) * 1.1)
    w = w * sstep(8.0, 20.0, z)
    kern = (hinten - w) * 22.0
    # ... und Tigerzacken, die schräg nach vorn-unten über die Flanken laufen
    zacken = np.full(len(q), 1e3, np.float32)
    for i, z0 in enumerate((27.0, 37.0, 47.0, 57.0, 67.0, 76.0)):
        sd = i * 1.3 + (x > 0) * 0.7
        c = z0 - 7.0 * (hinten - 0.5) + 1.2 * np.sin(hinten * 4.0 + sd)
        tip = 1.42 + 0.08 * np.sin(sd * 2.1)
        zacken = np.minimum(zacken, strich(hinten, z, c, 3.6 - 0.15 * i, 0.4, tip, 0.05, 0.65))
    R['saddle'] = np.maximum(np.minimum(kern, zacken), z - DRUCK_SCHNITT / S) * S   # nur am Körper (unter dem Halsschnitt)
    # Kopfkappe: Hinterkopf und Scheitel (hinter der Stirn), Brillenbügel, drei Stirnstreifen
    xh, yh, zh = qh[:, 0], qh[:, 1], qh[:, 2]
    phih = np.arctan2(np.abs(xh), -(yh - HEAD_C0[1]))
    rand = 1.15 + 0.12 * np.sin(zh * 0.31 + (xh > 0) * 0.9)          # welliger Rand der Kappe
    kappe = np.maximum((np.pi - phih - rand) * 30.0, -(zh - 88.0))
    # Zacken an den Kopfseiten (hinter der Brille nach vorn auslaufend)
    for i, z0 in enumerate((104.0, 116.0, 129.0)):
        sd = i * 1.7 + (xh > 0) * 0.6
        c = z0 - 4.0 * (np.pi - phih - 1.0) + 1.0 * np.sin(phih * 5 + sd)
        kappe = np.minimum(kappe, strich(np.pi - phih, zh, c, 3.0, 0.9, 1.95, 0.05, 0.6))
    scheitel = np.maximum(-(yh + 12.0), 146.0 - zh)
    stirn = np.full(len(q), 1e3, np.float32)
    for xi, sw, ln in ((-9.5, 2.8, 24), (0.0, 3.2, 28), (9.5, 2.8, 24)):
        c = xi * (1 + 0.004 * (yh + 30))
        stirn = np.minimum(stirn, strich(yh, xh, c, sw, -31, -31 + ln, 0.15, 0.4) + (1 - sstep(143, 148, zh)) * 5)
    R['cap'] = np.minimum(np.minimum(kappe, scheitel), stirn) * S
    # 2 mm Abstand zum Brillenkasten: darunter liegen die Rastnuten der Brille (Wand >= 1,6 mm)
    u_, w_, n_ = to_local(P['_ph'])
    R['cap'] = np.maximum(R['cap'], np.minimum(2.0 - visor2d(u_, w_), 20.0 - n_))
    # Brillenbügel: zwei schwarze Steckteile auf den erhabenen Bändern (0,8 mm breiter als das Band)
    R['buegel'] = np.maximum(temple_band(P['_ph']) - 0.8, (DRUCK_SCHNITT / S - z) * S)
    # weiße Blässe: V von der Kehle über die Brust bis zum Bauch zwischen den Vorderbeinen
    vee = np.abs(x) - (3.0 + 0.30 * (z - 8.0))
    R['blaze'] = np.maximum(np.maximum(np.maximum(vee, (phi - 0.6) * 25.0), 8.0 - z), z - DRUCK_SCHNITT / S) * S   # nur am Körper
    # Kinn und helle Schnauze (untere Hälfte der Schnurrhaarkissen)
    R['chin'] = np.minimum(P['chin'] - 0.8, smax(P['jowls'] - 0.8, (zh - 99.0) * S, 0.6))
    R['paws'] = np.minimum(P['paws'] - 0.3, P['feet'] - 0.3)
    R['nose'] = P['nose'] - 0.6
    inner_ear = None
    for sx in (-1, 1):
        a, b = EARS0[sx]
        qq = qh.copy(); yo = a[1] - 4
        qq[:, 1] = (qq[:, 1] - yo) * 1.9 + yo
        a2 = (a[0] + sx * 0.5, yo, a[2] + 2); b2 = (a[0] + (b[0] - a[0]) * 0.8, yo + (b[1] - a[1]) * 1.9 * 0.8, a[2] + (b[2] - a[2]) * 0.8)
        e = cone_seg(qq, a2, b2, 9.0, 1.0) / 1.9
        inner_ear = e if inner_ear is None else np.minimum(inner_ear, e)
    R['inner_ear'] = smax(inner_ear, qh[:, 1] - (EARS0[1][0][1] - 2.0), 0.5) * S
    R['mouth'] = mouth0(qh) * S                                # Mund: Rille (Gravur) im Kinnstück
    # Ohren ganz in Schwarz und als Vollteil an der Kappe, nur der Teil über der Kopfoberfläche (sonst ließe sich die
    # Kappe nicht aufstecken: die Ohren stehen unterschiedlich schräg)
    R['ears'] = smax(P['ears'], -head0(qh) * S, 0.4)
    if MISCH:
        R = misch_regionen(p, P, R)
    return R

# ---------------------------------------------------------------- Mischdruck: unten AMS, oben Steckteile
# Kopf und Körper liegen auf derselben Druckplatte. Bis MISCH_H über dem Bett (Körper) bzw. über der Halsnaht (Kopf)
# druckt das AMS die Farben direkt in die Haut ('paint'): Kinn, Schnauze, Mund, Nase, Wangenstreifen, Pfoten,
# Schwanzringe, Bein- und Keulenstreifen. Darüber ist alles dunkelbraun, Farbflächen sind Steckteile. Weil beide Teile
# in denselben Schichten liegen, kosten die Körperdetails keine zusätzlichen Farbwechsel.
MISCH = True
MISCH_H = 22.4            # Oberkante der AMS-Zone (Druckhöhe, knapp über der Nasenspitze bei 22,1 mm)
HAUT_T = 2.0              # Tiefe der gedruckten Farbe
FUGE_T, FUGE_S = 0.2, 0.15   # wie C_BOT / C_SIDE in build3.py: Steckteil 0,2 mm über der Zone, Tasche ab +0,05

def zonen_oben(z):
    return np.where(z < DRUCK_SCHNITT, MISCH_H, DRUCK_SCHNITT + MISCH_H)

def misch_regionen(p, P, R):
    q, qh = P['_q'], P['_qh']
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    xh, yh, zh = qh[:, 0], qh[:, 1], qh[:, 2]
    zw = np.asarray(p, np.float32)[:, 2]
    zt = zonen_oben(zw)
    kopf = DRUCK_SCHNITT - zw            # < 0 am Kopf
    koerper = zw - DRUCK_SCHNITT         # < 0 am Körper
    # -- Schnauze wie beim echten Milow: Schnurrhaarpolster hell (beige) mit Reihen dunkler Punkte, Kinn und Unterlippe
    #    weiß, Nase beige mit dunklem Rand, dunkler Strich von der Nase zum Mund und dunkle Mundlinie
    polster = np.maximum(P['jowls'] - 0.25 * S, kopf)
    kinn = np.minimum(P['chin'] - 0.15 * S, ell(qh, (0, -37.5, 96.2), (7.5, 5.0, 3.0)) * S)   # Kinn + Unterlippe
    phi = np.arctan2(np.abs(x), -(y - 4.0))
    kehle = np.maximum(np.maximum(np.abs(x) - (3.0 + 0.30 * (z - 8.0)), (phi - 0.6) * 25.0), zh - 95.0) * S
    weiss_kopf = np.maximum(np.minimum(kinn, kehle), kopf)
    # weiße Socken: Zehen und ein Stück darüber, Oberkante leicht gewellt. Die Blässe bleibt ein Steckteil bis ganz
    # unten (sonst stünde Weiß in jeder Schicht der Zone: ~80 Farbwechsel mehr)
    socke = np.maximum(np.minimum(P['paws'], P['feet']) - 3.5 * S, (z - (12.5 + 1.0 * np.sin(x * 0.7 + y * 0.4))) * S)
    weiss_koerper = np.maximum(np.minimum(np.minimum(P['paws'], P['feet']) - 0.2 * S, socke), koerper)
    nasenrand = np.maximum(np.abs(P['nose'] - 0.15) - 0.35, -(P['nose'] - 0.2))
    punkte = np.full(len(q), 1e3, np.float32)
    for pts in _whisker_dots():
        for c in pts:
            punkte = np.minimum(punkte, sph(qh, c, 0.8))
    mund = np.minimum(np.minimum(mouth_only0(qh) * S, punkte * S), nasenrand)
    # -- schwarz: Kappe (Hinterkopf) und Wangenstreifen am Kopf; Rückendecke, Schwanzringe, Bein- und Keulenstreifen
    wangen = np.full(len(q), 1e3, np.float32)
    phih = np.arctan2(np.abs(xh), -(yh - HEAD_C0[1]))
    for zi, w in ((101.0, 2.4), (108.5, 2.2)):
        wangen = np.minimum(wangen, strich(phih, zh, zi + 4.0 * (phih - 1.0), w, 1.05, 2.3, 0.3, 0.45))
    schwarz_kopf = np.maximum(np.minimum(R['cap'], wangen * S), kopf)
    t = chain_param(q, TAIL_PTS0)
    # Schwanz wie beim echten Milow: neun schmale dunkle Ringe, dunkle Spitze
    ring = np.abs(((t * 9.0 + 0.25) % 1.0) - 0.5) * (95.0 / 9.0) - 2.1
    ring = ring + (1 - sstep(0.08, 0.12, t)) * 5
    ring = np.minimum(ring, (0.95 - t) * 95.0)
    ring = np.maximum(ring, chain(q, TAIL_PTS0, [r + 3 for r in TAIL_R0]))
    bein = np.full(len(q), 1e3, np.float32)
    for sx in (-1, 1):                      # Vorderbeine: zwei kurze Striche außen
        lx = sx * x - 12.0
        legang = np.arctan2(lx, -(y + 21))
        for zi, sd in ((20.0, 0.3), (29.0, 1.1)):
            st = strich(legang, z, zi + 1.2 * np.sin(legang * 2 + sd), 2.0, 0.1, 2.4, 0.4, 0.3)
            bein = np.minimum(bein, st + (1 - sstep(8, 12, sx * x)) * 5)
        ang = np.arctan2(z - 20, -(y - 12)); rr = np.sqrt((y - 12) ** 2 + (z - 20) ** 2)   # Keulen: zwei Bögen
        side = sstep(14, 22, sx * x)
        for Rk, w in ((7.5, 2.6), (15.0, 3.0)):
            bein = np.minimum(bein, strich(ang, rr, Rk, w, 0.15, 2.5, 0.3, 0.3) + (1 - side) * 5)
    schwarz_koerper = np.maximum(np.minimum(np.minimum(R['saddle'], ring * S), bein * S), koerper)
    nur_zone = lambda d: np.maximum(d, zw - (zt + FUGE_T - FUGE_S))
    M = {'p_mund': nur_zone(np.maximum(mund, kopf)),
         'p_nase': nur_zone(np.maximum(P['nose'] - 0.2, kopf)),
         'p_weiss': nur_zone(np.minimum(weiss_kopf, weiss_koerper)),
         'p_polster': nur_zone(polster),
         'p_schwarz': nur_zone(np.minimum(schwarz_kopf, schwarz_koerper))}
    # Steckteile erst über der Zone
    for k in ('inner_ear', 'ears', 'cap', 'buegel', 'saddle'):
        M[k] = np.maximum(R[k], (zt + FUGE_T) - zw)
    M['blaze'] = R['blaze']
    return M

# Reihenfolge = Vorrang; Art: 'groove' = Rille, 'solid' = Vollteil, 'shell' = 2,4-mm-Schale; Teil = Steckteil-Name
EINLEGER_PRIORITY = ['mouth', 'nose', 'chin', 'paws', 'blaze', 'inner_ear', 'ears', 'cap', 'buegel', 'saddle']
EINLEGER_COLOR = {'mouth': 'black', 'nose': 'beige', 'chin': 'white', 'paws': 'white', 'blaze': 'white',
                  'inner_ear': 'beige', 'ears': 'black', 'cap': 'black', 'buegel': 'black', 'saddle': 'black'}
EINLEGER_ART = {'mouth': 'groove', 'nose': 'solid', 'chin': 'shell', 'paws': 'solid', 'blaze': 'shell',
                'inner_ear': 'shell', 'ears': 'solid', 'cap': 'shell', 'buegel': 'shell', 'saddle': 'shell'}
if MISCH:   # unten gedruckte Farben ('paint'), darüber Blässe, Kopfkappe (mit Ohren), Bügel und Rückendecke
    EINLEGER_PRIORITY = ['p_mund', 'p_nase', 'p_weiss', 'p_polster', 'p_schwarz', 'blaze', 'inner_ear', 'ears', 'cap', 'buegel', 'saddle']
    EINLEGER_COLOR.update({'p_mund': 'black', 'p_nase': 'beige', 'p_weiss': 'white', 'p_polster': 'beige', 'p_schwarz': 'black'})
    EINLEGER_ART.update({k: 'paint' for k in ('p_mund', 'p_nase', 'p_weiss', 'p_polster', 'p_schwarz')})
EINLEGER_TEIL = {'nose': 'Nase', 'chin': 'Kinn', 'paws': 'Pfote', 'blaze': 'Blaesse', 'ears': 'Kopfkappe',
                 'inner_ear': 'Innenohr', 'cap': 'Kopfkappe', 'buegel': 'Kopfkappe', 'saddle': 'Rueckendecke'}

def regions(p, P=None):
    if P is None:
        P = body_parts(p)
    if EINLEGER:
        return einleger_regionen(p, P)
    q, qh, P0 = P['_q'], P['_qh'], P['_P0']
    R = {}
    R['temples'] = P['temples'] - 0.3
    R['nose'] = P['nose'] - 0.6
    inner_ear = None
    for sx in (-1, 1):
        a, b = EARS0[sx]
        qq = qh.copy(); yo = a[1] - 4
        qq[:, 1] = (qq[:, 1] - yo) * 1.9 + yo
        a2 = (a[0] + sx * 0.5, yo, a[2] + 2); b2 = (a[0] + (b[0] - a[0]) * 0.8, yo + (b[1] - a[1]) * 1.9 * 0.8, a[2] + (b[2] - a[2]) * 0.8)
        e = cone_seg(qq, a2, b2, 9.0, 1.0) / 1.9
        inner_ear = e if inner_ear is None else np.minimum(inner_ear, e)
    R['inner_ear'] = smax(inner_ear, qh[:, 1] - (EARS0[1][0][1] - 2.0), 0.5) * S
    # wie beim echten Milow: weiße Pfoten, weißes Kinn und ein weißer Kragen (V von der Kehle in die Brust),
    # wenige kräftige schwarze Streifen auf dem Karamell-Fell
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    f = fell(q, FELL_AMP)
    zp = druckhoehe(np.asarray(p, np.float32))
    # Latz: V von der Brust die Kehle hinauf bis unters Kinn. Seitlich begrenzt durch den Winkel zur Vorderseite
    # (folgt der Rundung), oben durch die Kinnlinie in Kopf-Koordinaten (folgt der Kopfneigung), damit Kehle und
    # Kinn ohne braunen Ring ineinander übergehen.
    phi_f = np.arctan2(np.abs(x), -(y - 4.0))
    vee = np.abs(x) - (2.0 + 1.1 * (z - (LATZ_BAND[0] + 1.5) / S))   # V: Spitze knapp über dem Weiß-Band, breiter Kragen an der Kehle
    bib = np.maximum(np.maximum(vee, (phi_f - 0.62) * 25.0), np.maximum(46.0 - z, qh[:, 2] - 91.0))
    chin = smax(P['chin'] - 2.2, qh[:, 1] - (-36.0), 0.5)  # nur der vordere Teil: kleiner Fleck unter dem Mund
    # Pfoten rein weiß (glatte Kante), nur Kinn und Latz fransen aus
    bib = np.maximum(bib * S, 0.4 - im_band(zp, [LATZ_BAND]))   # Latz nur im Weiß-Band (Kehle und Hals)
    R['white'] = np.minimum(np.minimum(P['paws'] - 0.5, P['feet'] - 0.5), np.minimum(chin, bib) + f * S)
    band = im_band(zp, SCHWARZ_BAENDER)
    R['mouth'] = mouth0(qh) * S
    # schwarze Streifen nur in den Schwarz-Bändern; zum Bandrand hin laufen sie spitz aus statt gerade abgeschnitten
    # zu werden. Dazu ein kurzer Rückenstreifen (Milows Markenzeichen) im selben Band.
    stripes = ((comic_streifen0(q, qh) if COMIC else np.minimum(body_stripes0(q), head_stripes0(qh))) + 0.5 * f) * S
    R['stripes'] = np.maximum(stripes + 1.2 * np.maximum(0.0, 3.5 - band), 0.4 - band)
    return R

PRIORITY = ['temples', 'nose', 'mouth', 'inner_ear', 'white', 'stripes']
# Drei Filamente (Spulen im AMS), Farbschlüssel = Filament: 'caramel' = Grundfell und Kern (alles, was keinem Bereich
# gehört), 'black' = Streifen, Nase, Mund, Brillenbügel, Brille, USB-Klappe, 'white' = Kinn, Kragen, Innenohren, Pfoten.
REGION_COLOR = {'temples': 'black', 'nose': 'black', 'mouth': 'black', 'inner_ear': 'caramel',
                'white': 'white', 'stripes': 'black'}
_hx = lambda h: tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))
# Bambu PLA Matte Charcoal, Matte Caramel, Matte Ivory White (Werte = Filamente in export3.py)
RGB = {'black': _hx('#1B1B1B'), 'caramel': _hx('#AE835B'), 'white': _hx('#FFFFFF'), 'glass': (0.10, 0.14, 0.22),
       'brown': _hx('#7D6556'), 'beige': _hx('#F7E6DE')}
BASE_COLOR = 'caramel'
if EINLEGER:   # Grundkörper Matte Dark Brown, Einleger schwarz/weiß/beige
    PRIORITY, REGION_COLOR, BASE_COLOR = EINLEGER_PRIORITY, EINLEGER_COLOR, 'brown'

def color_label(p):
    P = body_parts(p)
    R = regions(p, P)
    lab = np.array([BASE_COLOR] * len(p), dtype=object)
    done = np.zeros(len(p), bool)
    for k in PRIORITY:
        m = (R[k] < 0) & ~done
        lab[m] = REGION_COLOR[k]
        done |= m
    g = glasses_sdf(P['_ph'])
    lab[(g < 0.3) & (body(p, P) > -0.05)] = 'black'
    return lab

def display_pocket(p):
    ph = to_head((p / S).astype(np.float32)) * S
    u, w, n = to_local(ph)
    d2 = rrect2(u, w, DISP_W / 2 + 0.2, DISP_H / 2 + 0.2, DISP_R + 0.2)
    return np.maximum(d2, np.maximum(-(n + 5), n - 1.0))

def model_preview(p):
    P = body_parts(p)
    g = glasses_sdf(P['_ph'])
    return np.maximum(np.minimum(body(p, P), g), -display_pocket(p))

# Hilfsfunktion für den Renderer (Display-Lokalkoordinaten)
def to_local_world(p):
    ph = to_head((p / S).astype(np.float32)) * S
    return to_local(ph)
