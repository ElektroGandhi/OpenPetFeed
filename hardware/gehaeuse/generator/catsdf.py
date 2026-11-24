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
TAIL_PTS0 = [(13, 29, 6.5), (27, 29, 6.5), (40, 14, 6.5), (45, -6, 6.5), (42, -26, 7.0), (35, -39, 8.5),
             (29, -46, 15.0), (29, -46, 24.0), (33, -43, 30.0)]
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
        if zi >= 58:                                       # Oberkörper: Streifen greifen weiter nach vorn
            lo = 0.45 + 0.1 * np.sin(seed * 2.3)
        d = np.minimum(d, tiger(phi, z, c, w, lo, np.pi + 0.35, 0.45, 0.05, seed))
    # Brust: 3 V-förmige 'Tabby-Halsketten', in der Mitte offen, Enden spitz
    for zc, w, sd in ((68.0, 2.1, 2.9), (74.5, 2.1, 0.5), (81.0, 1.9, 1.7)):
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

def head_real(ph):
    d = head_real_noplate(ph)
    u, w, n = to_local(ph)
    # Platte hinter der Brille: genug Wand (>= 1,6 mm) rund um den Steckschacht
    plate = round_extrude(superell2(u, w, 28.5, 17.5, 4.0), np.maximum(PLATE_N - n, n - 25.0), 1.0)
    return smin(d, plate, 6)

TEMPLE_A0, TEMPLE_A1 = np.radians(42.0), np.radians(118.0)

def temples(ph, headd):
    """Breite Blindenbrillen-Bügel: flache Bänder auf der Kopfoberfläche (Teil des Kopfes, schwarz)."""
    x, y, z = ph[:, 0], ph[:, 1], ph[:, 2]
    a = np.arctan2(np.abs(x), -(y + 6.0 * S))
    t = np.clip((a - TEMPLE_A0) / (TEMPLE_A1 - TEMPLE_A0), 0, 1)
    zc = DISP_Z + 0.5 + 2.5 * t
    h = 10.0 - 3.5 * t
    dz = np.abs(z - zc) - h
    da = np.maximum(TEMPLE_A0 - a, a - TEMPLE_A1) * 30.0
    band = round_extrude(dz, da, 3.0)
    shell = np.maximum(headd - 2.0, -headd - 1.0)
    return smax(band, shell, 0.6)

def glasses_sdf(ph):
    """Abnehmbares Brillenteil (nur für Vorschau; Druckteil wird exakt mit manifold gebaut)."""
    u, w, n = to_local(ph)
    frame = round_extrude(lens2d(u, w), np.maximum(-n, n - FRAME_T), 0.8)
    plug = np.maximum(rrect2(u, w, PLUG_HW, PLUG_HH, PLUG_R), np.maximum(FRAME_T - 0.5 - n, n - N_BACK))
    return np.minimum(frame, plug)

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
    recess = np.maximum(lens2d(u, w) - 0.3, n - PLATE_N)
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

def regions(p, P=None):
    if P is None:
        P = body_parts(p)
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
    # wie beim echten Milow: weiße Pfoten, weißes Kinn und ein weißer Latz (V-förmig von der Kehle in die Brust),
    # darunter ein warmer Ockerbauch; Ocker auch an den Backen neben der Nase
    x, y, z = q[:, 0], q[:, 1], q[:, 2]
    f = fell(q)
    # Latz: V von der Brust die Kehle hinauf bis unters Kinn. Seitlich begrenzt durch den Winkel zur Vorderseite
    # (folgt der Rundung), oben durch die Kinnlinie in Kopf-Koordinaten (folgt der Kopfneigung), damit Kehle und
    # Kinn ohne braunen Ring ineinander übergehen.
    phi_f = np.arctan2(np.abs(x), -(y - 4.0))
    vee = np.abs(x) - (2.5 + 0.55 * (z - 46.0))           # V: schmal unten in der Brust, breit an der Kehle
    bib = np.maximum(np.maximum(vee, (phi_f - 0.62) * 25.0), np.maximum(46.0 - z, qh[:, 2] - 91.0))
    chin = smax(P['chin'] - 2.2, qh[:, 1] - (-36.0), 0.5)  # nur der vordere Teil: kleiner Fleck unter dem Mund
    # Pfoten rein weiß (glatte Kante), nur Kinn und Latz fransen aus
    R['white'] = np.minimum(np.minimum(P['paws'] - 0.5, P['feet'] - 0.5), np.minimum(chin, bib * S) + f * S)
    # helle Partien wie am echten Milow: Band an Bauch und unteren Flanken (die Streifen laufen darüber),
    # Oberkante wellig; dazu die Backen neben der Nase (Schnurrhaarkissen)
    phi = np.arctan2(np.abs(x), -(y - 4.0))
    belly = (z - (27.0 + 3.0 * np.sin(phi * 3.1) + 2.0 * np.sin(x * 0.37))) + np.maximum(phi - 2.2, 0) * 12
    R['light'] = np.minimum(P['jowls'] - 1.0, belly * S) + f * S
    R['mouth'] = mouth0(qh) * S
    R['black'] = (np.minimum(np.minimum(body_stripes0(q), head_stripes0(qh)), spine0(q, qh)) + 0.5 * f) * S
    return R

PRIORITY = ['temples', 'nose', 'mouth', 'inner_ear', 'white', 'black', 'light']   # Streifen laufen über das Helle
# Vier Filamente (die Spulen im AMS): 'fur' = Grundfell (Haut 2 mm, build3.py), 'black' = Streifen, Nase, Brille,
# USB-Klappe und der ganze Kern, 'light' = Bauchband, Backen, Innenohren, 'white' = Kinn, Kehle, Latz, Pfoten.
REGION_COLOR = {'temples': 'black', 'nose': 'black', 'mouth': 'black', 'inner_ear': 'light',
                'white': 'white', 'light': 'light', 'black': 'black'}
_hx = lambda h: tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))
# Bambu PLA Matte Caramel, Matte Charcoal, Basic Beige, Matte Ivory White (Werte = Filamente in export3.py)
RGB = {'fur': _hx('#AE835B'), 'black': _hx('#1B1B1B'), 'light': _hx('#F7E6DE'),
       'white': _hx('#FFFFFF'), 'glass': (0.10, 0.14, 0.22)}

def color_label(p):
    P = body_parts(p)
    R = regions(p, P)
    lab = np.array(['fur'] * len(p), dtype=object)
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
