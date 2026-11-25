"""Schätzt Farbwechsel und Druckzeit direkt aus dem SDF-Modell (ohne Meshing, ohne Slicer), Schicht für Schicht.
Kopf und Körper liegen nebeneinander auf der Platte: Druckschicht h enthält den Körper bei z = h und den Kopf bei
z = h + Z_CUT (der Kopf wird um die Schnitthöhe versetzt gedruckt), dazu Brille (schwarz, 0-14 mm) und USB-Klappe
(schwarz, 0-20 mm). Innen (tiefer als die Haut) gilt die Kernfarbe.
  python farbwechsel.py [schichthöhe=0.28] [kern=black] [raster=1.2]
Ausgabe: Wechsel gesamt, Bänder mit gleicher Farbmenge, geschätzte Zeit (Eichung: P1S, Bambu Studio 02.08:
92 s je Wechsel; reine Druckzeit 7,5 h bei 0,2 mm, ~ proportional zur Schichtzahl)."""
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import catsdf as C

LH = float(sys.argv[1]) if len(sys.argv) > 1 else 0.28
CORE = sys.argv[2] if len(sys.argv) > 2 else 'black'
STEP = float(sys.argv[3]) if len(sys.argv) > 3 else 1.2
Z_CUT, SKIN = 61.5, 2.0
EXTRA = [('black', 0.0, 14.1), ('black', 0.0, 20.0)]   # Brille, USB-Klappe (ganz schwarz)
SEC_PER_CHANGE, PRINT_H_AT_02, LAYERS_AT_02 = 92.0, 7.5, 362

xs = np.arange(-44, 44, STEP); ys = np.arange(-44, 32, STEP)
X, Y = np.meshgrid(xs, ys, indexing='ij'); X = X.ravel(); Y = Y.ravel()


def colours_at(z, zmin, zmax):
    if not (zmin <= z < zmax):
        return set()
    p = np.stack([X, Y, np.full(X.size, z)], 1).astype(np.float32)
    P = C.body_parts(p)
    d = C.body(p, P)
    inside = d < 0
    if not inside.any():
        return set()
    q = p[inside]
    lab = C.color_label(q)
    deep = d[inside] < -SKIN
    # tief innen gilt die Kernfarbe (Nase und Brillenbügel erscheinen über ihre Oberfläche ohnehin in der Haut)
    out = set(lab[~deep])
    if deep.any():
        out.add(CORE)
    return out


hs = [0.2]
while hs[-1] + LH < 76:
    hs.append(round(hs[-1] + LH, 3))
layers = []
for h in hs:
    z = h - LH / 2
    s = colours_at(z, 0, Z_CUT) | colours_at(z + Z_CUT, Z_CUT, 200)
    s |= {c for c, a, b in EXTRA if a <= z < b}
    if s:
        layers.append((h, frozenset(s)))

changes, last, bands = 0, None, []
for i, (h, s) in enumerate(layers):
    n = len(s) - 1 + (0 if last in s or last is None else 1)
    changes += n
    nxt = layers[i + 1][1] if i + 1 < len(layers) else s
    common = [c for c in s if c in nxt and c != last] or [c for c in s if c != last] or list(s)
    last = common[0] if len(s) > 1 else next(iter(s))
    if bands and bands[-1][2] == s:
        bands[-1][1] = h
    else:
        bands.append([h, h, s])
print(f'Schichthöhe {LH} mm, Kern {CORE}: {len(layers)} Schichten, ca. {changes} Farbwechsel')
for a, b, s in bands:
    print(f'  {a:5.1f}-{b:5.1f} mm  {", ".join(sorted(s))}')
t = PRINT_H_AT_02 * len(layers) / LAYERS_AT_02 + changes * SEC_PER_CHANGE / 3600
print(f'geschätzt: Druck {PRINT_H_AT_02 * len(layers) / LAYERS_AT_02:.1f} h + Wechsel {changes * SEC_PER_CHANGE / 3600:.1f} h = {t:.1f} h')
