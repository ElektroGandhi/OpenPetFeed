"""Milow -> Standard-3MF mit Farbmaterialien (basematerials) je Teil + STL + Vorschaubilder.
Bambu Studio erkennt die Farben beim Import (Farbzuordnungs-Dialog) und ordnet sie den Filamenten zu."""
import sys, os, io, pickle, uuid, zipfile, struct, numpy as np
from manifold3d import Manifold, Mesh, CrossSection, JoinType
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt

src, outdir = sys.argv[1], sys.argv[2]
ONLY_BLOCK = '--nur-sperren' in sys.argv   # nur out/sperre (Stützensperre, Prüfvolumen) neu schreiben
os.makedirs(outdir, exist_ok=True)
d = pickle.load(open(src, 'rb'))
ZC = d['z_cut']

# Filamente (Bambu PLA): Grundkörper Matte Dark Brown, Einleger Matte Charcoal / Matte Ivory White / Basic Beige
FIL = [('braun', 'brown', '#7D6556'), ('schwarz', 'black', '#000000'), ('weiss', 'white', '#FFFFFF'), ('beige', 'beige', '#F7E6DE')]
SLOT = {key: i + 1 for i, (_, key, _) in enumerate(FIL)}
NAME = {key: n for (n, key, _) in FIL}
HEX = {key: hx for (_, key, hx) in FIL}
HEX['glass'] = '#1A2440'

def mk(vf):
    return Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
def arr(m):
    mm = m.to_mesh()
    return np.asarray(mm.vert_properties)[:, :3].astype(np.float64), np.asarray(mm.tri_verts).astype(np.int64)

# ---------------------------------------------------------------- Objekte in Druckausrichtung
order = [k for (_, k, _) in FIL]
head_w = {c: mk(d['head'][c]) for c in order if c in d['head']}
body_w = {c: mk(d['body'][c]) for c in order if c in d['body']}
glasses_p = mk(d['glasses'])           # Druckkoordinaten (Front auf dem Bett)
cradle_l_p = mk(d['cradle_l']).transform(d['cr2print_l'])     # USB-Halbschalen: Trennfläche auf dem Bett
cradle_r_p = mk(d['cradle_r']).transform(d['cr2print_r'])

OBJECTS = [
    ('Kater_Koerper', [(f'Koerper_{NAME[c]}', c, m) for c, m in body_w.items()], (68.0, 82.0), 0.0),
    ('Kater_Kopf', [(f'Kopf_{NAME[c]}', c, m.translate([0, 0, -ZC])) for c, m in head_w.items()], (186.0, 84.0), 0.0),
    ('Brille_Displaytraeger', [('Brille_schwarz', 'black', glasses_p)], (72.0, 196.0), 0.0),
    ('USB_Halbschale_L', [('USB_Halbschale_L_schwarz', 'black', cradle_l_p)], (176.0, 200.0), 0.0),
    ('USB_Halbschale_R', [('USB_Halbschale_R_schwarz', 'black', cradle_r_p)], (200.0, 200.0), 0.0),
]

# ---------------------------------------------------------------- Steckteile (einfarbig, je in Druckausrichtung)
def rot_to_z(dv):
    """Drehung, die die Einsteckrichtung d (nach außen) auf +z legt: Außenseite oben, Stifte nach unten"""
    a = np.asarray(dv, float) / np.linalg.norm(dv); b = np.array([0.0, 0.0, 1.0])
    v = np.cross(a, b); c = float(a @ b); sn = np.linalg.norm(v)
    if sn < 1e-9: return np.eye(3) if c > 0 else np.diag([1.0, -1.0, -1.0])
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K * ((1 - c) / sn ** 2)
STUECKE = d.get('stuecke', {})
if STUECKE:   # Plattenordner neu anlegen: alte Aufteilungen (z. B. eine Platte je Farbe) dürfen nicht liegen bleiben
    import shutil; shutil.rmtree(os.path.join(outdir, 'platten'), ignore_errors=True)
stueck_w = {nm: mk(st['mesh']) for nm, st in STUECKE.items()}
for nm, st in STUECKE.items():
    m = stueck_w[nm]
    if not nm.startswith('Pfote'):
        m = m.transform(np.hstack([rot_to_z(st.get('druck', st['d'])), np.zeros((3, 1))]))   # Drucklage
    bb = m.bounding_box()
    m = m.translate([-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]])
    OBJECTS.append((nm, [(f'{nm}_{NAME[st["color"]]}', st['color'], m)], (0.0, 0.0), 0.0))
# Druckplatten je Farbe (kein Farbwechsel): Objektname -> Farbe des Objekts
PLATTE = {o: plist[0][1] for o, plist, _, _ in OBJECTS}
platte_von = lambda o: NAME[PLATTE[o]]   # eine Platte je Farbe (braun mit AMS, die übrigen einfarbig)
# Plätze der Steckteile in der Standard-3MF: Reihen unterhalb der Grundteile (nicht überlappend)
xc, yc, row_h = 10.0, -20.0, 0.0
for i, (oname, plist, pos, z0) in enumerate(OBJECTS):
    if oname not in STUECKE: continue
    bb = plist[0][2].bounding_box(); w, h = bb[3] - bb[0], bb[4] - bb[1]
    if xc + w > 250: xc, yc, row_h = 10.0, yc - row_h - 8.0, 0.0
    OBJECTS[i] = (oname, plist, (xc + w / 2, yc - h / 2), z0)
    xc += w + 8.0; row_h = max(row_h, h)

def mesh_xml(v, f):
    out = io.StringIO()
    out.write('<mesh><vertices>\n')
    out.write(''.join(f'<vertex x="{a:.4f}" y="{b:.4f}" z="{c:.4f}"/>\n' for a, b, c in v))
    out.write('</vertices><triangles>\n')
    out.write(''.join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>\n' for a, b, c in f))
    out.write('</triangles></mesh>')
    return out.getvalue()

def write_stl(fn, v, f):
    tri = v[f].astype(np.float32)
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    rec = np.zeros(len(f), dtype=[('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')])
    rec['n'] = n; rec['v'] = tri
    with open(fn, 'wb') as fh:
        fh.write(b'Milow - OpenCatFeed'.ljust(80, b' ')); fh.write(struct.pack('<I', len(f))); fh.write(rec.tobytes())
stl_dir = os.path.join(outdir, 'stl'); os.makedirs(stl_dir, exist_ok=True)

MAT_ID = 1
mat_index = {key: i for i, (_, key, _) in enumerate(FIL)}
res = ['<basematerials id="1">\n'] + [f' <base name="{n}" displaycolor="{hx}FF"/>\n' for (n, key, hx) in FIL] + ['</basematerials>\n']
items = []
next_id = 2
for oi, (oname, plist, (px, py), _) in enumerate(OBJECTS):
    allv = np.vstack([arr(m)[0] for (_, _, m) in plist])
    c0 = np.array([(allv[:, 0].min() + allv[:, 0].max()) / 2, (allv[:, 1].min() + allv[:, 1].max()) / 2, allv[:, 2].min()])
    comp = []
    for (pname, key, m) in plist:
        if ONLY_BLOCK: continue
        m2 = m.simplify(0.015) if m.num_tri() > 20000 else m
        v, f = arr(m2); v = v - c0
        res.append(f'<object id="{next_id}" type="model" name="{pname}" pid="{MAT_ID}" pindex="{mat_index[key]}">\n{mesh_xml(v, f)}\n</object>\n')
        comp.append(next_id); next_id += 1
        write_stl(os.path.join(stl_dir, f'{oname}__{pname}.stl'), v + [px, py, 0], f)
        if STUECKE:   # zusätzlich je Druckplatte (eine Farbe je Platte, für die Bambu-Projekte)
            pd = os.path.join(outdir, 'platten', platte_von(oname), 'stl'); os.makedirs(pd, exist_ok=True)
            write_stl(os.path.join(pd, f'{oname}__{pname}.stl'), v, f)
            if oname.startswith('USB_Halbschale'):   # eigene kleine Platte: nur der Einsatz (Nachdruck ohne den Rest)
                pd = os.path.join(outdir, 'platten', 'schwarz_usb', 'stl'); os.makedirs(pd, exist_ok=True)
                write_stl(os.path.join(pd, f'{oname}__{pname}.stl'), v, f)
    if oname == 'Kater_Kopf' and 'head_blocker' in d:
        # Stützensperre (für die Bambu-Projekte, nicht für den Druck): gleiche Lage wie der Kopf
        os.makedirs(os.path.join(outdir, 'sperre'), exist_ok=True)
        v, f = arr(mk(d['head_blocker']).translate([0, 0, -ZC]))
        write_stl(os.path.join(outdir, 'sperre', 'Kater_Kopf__Stuetzsperre.stl'), v - c0 + [px, py, 0], f)
        if STUECKE:
            sd_ = os.path.join(outdir, 'platten', platte_von(oname), 'sperre'); os.makedirs(sd_, exist_ok=True)
            write_stl(os.path.join(sd_, 'Kater_Kopf__Stuetzsperre.stl'), v - c0, f)
    if oname == 'Kater_Koerper' and 'body_cavities' in d:   # Sperre auch in den Hohlräumen des Körpers
        os.makedirs(os.path.join(outdir, 'sperre'), exist_ok=True)
        v, f = arr(mk(d['body_cavities']))
        write_stl(os.path.join(outdir, 'sperre', 'Kater_Koerper__Stuetzsperre.stl'), v - c0 + [px, py, 0], f)
        if STUECKE:
            sd_ = os.path.join(outdir, 'platten', platte_von(oname), 'sperre'); os.makedirs(sd_, exist_ok=True)
            write_stl(os.path.join(sd_, 'Kater_Koerper__Stuetzsperre.stl'), v - c0, f)
    res.append(f'<object id="{next_id}" type="model" name="{oname}">\n<components>\n' +
               ''.join(f' <component objectid="{cid}"/>\n' for cid in comp) + '</components>\n</object>\n')
    items.append(f' <item objectid="{next_id}" transform="1 0 0 0 1 0 0 0 1 {px:.3f} {py:.3f} 0"/>\n')
    next_id += 1
if ONLY_BLOCK:
    print('Sperren geschrieben:', sorted(os.listdir(os.path.join(outdir, 'sperre'))))
    sys.exit(0)
main = ('<?xml version="1.0" encoding="UTF-8"?>\n'
        '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">\n'
        ' <metadata name="Title">Milow - OpenCatFeed</metadata>\n'
        ' <metadata name="Designer">Claude</metadata>\n'
        ' <metadata name="Application">OpenCatFeed-Gehaeuse-Generator</metadata>\n'
        '<resources>\n' + ''.join(res) + '</resources>\n<build>\n' + ''.join(items) + '</build>\n</model>\n')

# ---------------------------------------------------------------- Vorschau (zusammengebaut / Explosion)
L2W = d['loc2world']
def xf(m, M34):
    out = m.transform(M34)
    return out
disp_cs = CrossSection.square([44.5 - 11.5, 24.55 - 11.5], center=True).offset(5.75, JoinType.Round, circular_segments=48)
display_loc = Manifold.extrude(disp_cs, 6.6).translate([0, 0, 1.0])

def scene(explode=0.0):
    sc = []
    for c, m in body_w.items(): sc.append((c, m))
    for c, m in head_w.items(): sc.append((c, m.translate([0, 0, explode])))
    gl = glasses_p.translate([0, 0, -explode * 0.8]); dl = display_loc.translate([0, 0, -explode * 1.6])
    sc.append(('black', xf(gl, L2W).translate([0, 0, explode]))); sc.append(('glass', xf(dl, L2W).translate([0, 0, explode])))
    sc.append(('black', mk(d['cradle']).transform(d['cr2world']).translate([0, explode * 0.9, 0])))
    for nm, st in STUECKE.items():   # Steckteile: entlang ihrer Einsteckrichtung herausgezogen
        dz = explode if st['side'] == 'head' else 0.0
        sc.append((st['color'], stueck_w[nm].translate((np.asarray(st['d']) * explode * 0.7 + [0, 0, dz]).tolist())))
    return [(c, arr(m)) for c, m in sc]

def render(sc, az, el, res=560, ext=80.0, center=(0, -4, 66)):
    a, e = np.radians(az), np.radians(el)
    fwd = np.array([np.sin(a) * np.cos(e), np.cos(a) * np.cos(e), -np.sin(e)])
    right = np.cross(fwd, [0, 0, 1]); right /= np.linalg.norm(right); up = np.cross(right, fwd)
    img = np.ones((res, res, 3)) * np.array([0.94, 0.95, 0.97]); zb = np.full(res * res, np.inf)
    Lg = np.array([-0.4, -0.7, 0.6]); Lg /= np.linalg.norm(Lg)
    g = [(i / 5, j / 5, (5 - i - j) / 5) for i in range(6) for j in range(6 - i)]
    for key, (v, f) in sc:
        tri = v[f]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        area = np.linalg.norm(n, axis=1); n /= area[:, None] + 1e-12
        col = np.array([int(HEX[key][i:i + 2], 16) / 255 for i in (1, 3, 5)])
        shade = np.clip(0.38 + 0.25 * np.abs(n @ fwd) + 0.55 * np.clip(n @ Lg * np.sign(-(n @ fwd) + 1e-9), 0, 1), 0, 1.2)
        emax = np.max(np.stack([np.linalg.norm(tri[:, 1] - tri[:, 0], axis=1), np.linalg.norm(tri[:, 2] - tri[:, 1], axis=1),
                                np.linalg.norm(tri[:, 0] - tri[:, 2], axis=1)], 1), 1)
        lvl = np.clip(np.ceil(emax / (ext * 2 / res) * 1.5), 2, 160).astype(int)
        for k in np.unique(lvl):
            sel = lvl == k
            T = tri[sel]; sh = shade[sel]
            gg = [(i / k, j / k, (k - i - j) / k) for i in range(k + 1) for j in range(k + 1 - i)]
            for bw in gg:
                pts = (T * np.array(bw)[None, :, None]).sum(1) - np.array(center)
                px = ((pts @ right) / ext * 0.5 + 0.5) * res; py = (0.5 - (pts @ up) / ext * 0.5) * res
                dep = pts @ fwd
                ok = (px >= 0) & (px < res) & (py >= 0) & (py < res)
                idx = py[ok].astype(int) * res + px[ok].astype(int); dd = dep[ok]; s2 = sh[ok]
                np.minimum.at(zb, idx, dd)
                win = dd <= zb[idx] + 1e-9
                img.reshape(-1, 3)[idx[win]] = np.clip(col[None] * s2[win][:, None], 0, 1)
    return img

sc0 = scene(0.0)
fig, axs = plt.subplots(2, 3, figsize=(15, 10))
for ax, (a, e) in zip(axs.flat, [(0, 5), (35, 15), (90, 0), (160, 15), (215, 20), (-30, -10)]):
    ax.imshow(render(sc0, a, e)); ax.axis('off'); ax.set_title(f'{a}°/{e}°')
plt.tight_layout(); plt.savefig(os.path.join(outdir, 'vorschau.png'), dpi=80); plt.close()
scx = scene(28.0)
fig, axs = plt.subplots(1, 2, figsize=(12, 7))
for ax, (a, e) in zip(axs, [(30, 12), (150, 20)]):
    ax.imshow(render(scx, a, e, ext=95, center=(0, -15, 80))); ax.axis('off')
plt.suptitle('Explosionsansicht: Körper | Kopf | Brille | Display' + (' | Steckteile' if STUECKE else '')); plt.tight_layout()
plt.savefig(os.path.join(outdir, 'explosion.png'), dpi=80); plt.close()
thumb = render(sc0, 30, 15, res=512)
tp = os.path.join(outdir, '_t.png'); plt.imsave(tp, thumb); thumb_png = open(tp, 'rb').read(); os.remove(tp)

CT = ('<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">\n'
      ' <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>\n'
      ' <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>\n'
      ' <Default Extension="png" ContentType="image/png"/>\n</Types>\n')
RELS = ('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
        ' <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n'
        ' <Relationship Target="/Metadata/thumbnail.png" Id="rel1" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/thumbnail"/>\n'
        '</Relationships>\n')
path3mf = os.path.join(outdir, 'Milow_Standard.3mf')
with zipfile.ZipFile(path3mf, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    z.writestr('[Content_Types].xml', CT)
    z.writestr('_rels/.rels', RELS)
    z.writestr('3D/3dmodel.model', main)
    z.writestr('Metadata/thumbnail.png', thumb_png)
print('3MF', path3mf, round(os.path.getsize(path3mf) / 1e6, 2), 'MB')
for oname, plist, pos, _ in OBJECTS:
    allv = np.vstack([arr(m)[0] for (_, _, m) in plist])
    print(f'{oname:24s} Größe {np.ptp(allv, 0).round(1)}  Teile: ' + ', '.join(f'{p}({NAME[k]})' for p, k, _ in plist))
