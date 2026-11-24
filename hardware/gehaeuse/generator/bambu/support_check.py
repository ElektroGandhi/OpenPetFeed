"""Prüft im G-Code, dass keine Stütze in einem geschlossenen Hohlraum steht.
  python support_check.py <plate_1.gcode> <projekt.3mf>
Die Hohlräume sind die Stützensperren im Projekt (Teiltyp support_blocker: Halsbuchse, Nockentaschen und Kabelkanal
im Kopf, Hohlraum und Kanal im Körper). Ihre Lage auf der Platte kommt aus dem Projekt selbst (Bauteil- und
Objekt-Transformationen), so wie Bambu Studio die Objekte angeordnet und gedreht hat. Bei manchen Druckern liegt der
G-Code dazu um ~1 mm versetzt: die gedruckten Außenwände werden deshalb auf die Modellkontur ausgerichtet."""
import sys, re, zipfile, collections, numpy as np
import xml.etree.ElementTree as ET
from manifold3d import Manifold, Mesh
from matplotlib.path import Path

gcode, p3 = sys.argv[1:3]
DEPTH = 0.6   # die Sperren sind 0,5 mm größer als die Hohlräume (build3.py GROW)
z3 = zipfile.ZipFile(p3)
NS = {'m': 'http://schemas.microsoft.com/3dmanufacturing/core/2015/02', 'p': 'http://schemas.microsoft.com/3dmanufacturing/production/2015/06'}
P_PATH = '{%s}path' % NS['p']

def mat(s):   # 3MF: 12 numbers, row vector convention [x y z 1] * M
    a = np.array([float(x) for x in s.split()]).reshape(4, 3)
    return a
def apply(M, v):
    return v @ M[:3] + M[3]

ms = z3.read('Metadata/model_settings.config').decode()
root = ET.fromstring(ms)
name_of, blockers, normals = {}, collections.defaultdict(list), collections.defaultdict(list)   # id -> name / part ids
types = collections.Counter()
for o in root.findall('object'):
    oid = o.get('id')
    name_of[oid] = next((m.get('value') for m in o.findall('metadata') if m.get('key') == 'name'), oid)
    for part in o.findall('part'):
        types[part.get('subtype')] += 1
        if part.get('subtype') == 'support_blocker': blockers[oid].append(part.get('id'))
        if part.get('subtype') == 'normal_part': normals[oid].append(part.get('id'))
inst = dict(re.findall(r'<metadata key="object_id" value="(\d+)"/>\s*<metadata key="instance_id" value="\d+"/>\s*<metadata key="identify_id" value="(\d+)"/>', ms))
label_name = {lbl: name_of[oid] for oid, lbl in inst.items()}
print('Teiltypen im Projekt:', dict(types))

model = ET.fromstring(z3.read('3D/3dmodel.model'))
items = {it.get('objectid'): mat(it.get('transform')) for it in model.find('m:build', NS).findall('m:item', NS)}
sub_cache = {}
def sub_mesh(path, oid):
    if path not in sub_cache: sub_cache[path] = ET.fromstring(z3.read(path.lstrip('/')))
    for o in sub_cache[path].find('m:resources', NS).findall('m:object', NS):
        if o.get('id') == oid:
            me = o.find('m:mesh', NS)
            v = np.array([[float(x.get(k)) for k in 'xyz'] for x in me.find('m:vertices', NS)])
            t = np.array([[int(x.get(k)) for k in ('v1', 'v2', 'v3')] for x in me.find('m:triangles', NS)])
            return v, t
cav, solid = {}, {}
for o in model.find('m:resources', NS).findall('m:object', NS):
    oid = o.get('id')
    comps = o.find('m:components', NS)
    if oid not in blockers or comps is None: continue
    for c in comps.findall('m:component', NS):
        kind = cav if c.get('objectid') in blockers[oid] else solid if c.get('objectid') in normals[oid] else None
        if kind is None: continue
        v, t = sub_mesh(c.get(P_PATH), c.get('objectid'))
        v = apply(items[oid], apply(mat(c.get('transform')), v))
        mesh = Mesh(vert_properties=v.astype(np.float32), tri_verts=t.astype(np.uint32))
        mesh.merge()   # Bambu legt beim Speichern sehr nahe Eckpunkte zusammen (Kanten mit 4 Flächen) - wieder schließen
        m = Manifold(mesh)
        assert m.status() == m.status().NoError, f'{name_of[oid]}: Teil nicht geschlossen ({m.status()})'
        kind[name_of[oid]] = kind[name_of[oid]] + m if name_of[oid] in kind else m

sup = collections.defaultdict(list)       # object -> support points (x, y, z)
walls = collections.defaultdict(list)     # object -> outer wall points (x, y, z)
z = feat = obj = None
x = y = 0.0
rx, ry, re_ = re.compile(r' X(-?[\d.]+)'), re.compile(r' Y(-?[\d.]+)'), re.compile(r' E(-?[\d.]+)')
for line in open(gcode):
    if line.startswith('; Z_HEIGHT:'): z = float(line.split(':')[1]); continue
    if line.startswith('; FEATURE:'): feat = line.split(':', 1)[1].strip(); continue
    if line.startswith('; start printing object, unique label id:'): obj = label_name.get(line.split(':')[1].strip()); continue
    if line.startswith('; stop printing object'): obj = None; continue
    if not line.startswith('G1 '): continue
    px, py = x, y
    m = rx.search(line); x = float(m.group(1)) if m else x
    m = ry.search(line); y = float(m.group(1)) if m else y
    e = re_.search(line)
    # only real extrusion lines: an E move without XY travel is the un-retract after a travel, which Bambu Studio
    # 02.08 writes before the next "; FEATURE:" comment (it would count as support at the start of an outer wall)
    moved = abs(x - px) > 1e-3 or abs(y - py) > 1e-3
    if obj and e and moved and float(e.group(1)) > 0 and feat and feat.startswith('Support'): sup[obj].append((x, y, z))
    if obj and e and float(e.group(1)) > 0 and feat == 'Outer wall': walls[obj].append((x, y, z))

def align(obj):
    """translation G-code -> project: printed outer walls onto the model contour (a few layers, ICP)"""
    w = np.array(walls[obj]); zs = np.unique(w[:, 2])
    pick = zs[np.linspace(len(zs) * 0.1, len(zs) * 0.9, 6).astype(int)]
    t = np.zeros(2)
    for _ in range(30):   # bis zur Konvergenz (8 reichten nicht immer: Rest blieb bei 0,6 mm hängen)
        disp, dist = [], []
        for zz in pick:
            q = w[w[:, 2] == zz][:, :2] + t
            loops = [np.asarray(p) for p in solid[obj].slice(zz - 0.1).to_polygons()]
            if not loops or not len(q): continue
            P = np.vstack(loops)
            i = np.argmin(np.hypot(q[:, None, 0] - P[None, :, 0], q[:, None, 1] - P[None, :, 1]), axis=1)
            disp.append(P[i] - q); dist.append(np.hypot(*(P[i] - q).T))
        d = np.vstack(disp)
        t = t + np.median(d, axis=0)
    return t, float(np.median(np.concatenate(dist)))

ok = types.get('support_blocker', 0) >= len(cav) and len(cav) > 0
ALIGN_MAX = 0.6   # Wand–Kontur nach dem Abgleich: ~halbe Linienbreite; mehr = Lage unsicher, Ergebnis ungültig
for obj in sorted(set(sup) | set(cav)):
    s = np.array(sup[obj]) if sup[obj] else np.zeros((0, 3))
    line = f'{obj:24s} Stützlinien {len(s):6d}'
    if obj in cav:
        t, res = align(obj)
        s = s + [t[0], t[1], 0] if len(s) else s
        line += f' | Abgleich G-Code→Projekt ({t[0]:+.2f}, {t[1]:+.2f}) mm, Wand–Kontur danach {res:.2f} mm'
        # the blocker is 0.5 mm larger than the cavities: count only what is deeper inside (= in the cavity)
        inside, edge, where = 0, 0, []
        for zz in np.unique(s[:, 2]) if len(s) else []:
            layer = s[s[:, 2] == zz][:, :2]
            for poly in cav[obj].slice(zz - 0.1).to_polygons():
                poly = np.asarray(poly)
                m = Path(poly).contains_points(layer)
                if not m.any(): continue
                q = layer[m]
                a, b = poly, np.roll(poly, -1, 0)
                ab = b - a
                t = np.clip(((q[:, None, :] - a[None]) * ab[None]).sum(-1) / ((ab * ab).sum(-1)[None] + 1e-12), 0, 1)
                d = np.min(np.linalg.norm(q[:, None, :] - (a[None] + t[..., None] * ab[None]), axis=-1), axis=1)
                deep = d > DEPTH
                inside += int(deep.sum()); edge += int((~deep).sum())
                where += [(round(float(zz), 1), round(float(x_), 1), round(float(y_), 1)) for (x_, y_) in q[deep][:3]]
        bb = cav[obj].bounding_box()
        line += f'\n      im Hohlraum: {inside}, am Rand der Sperre: {edge} (Sperre z {bb[2]:.0f}…{bb[5]:.0f})'
        if where: line += f'\n      z/x/y: {where[:6]}'
        ok &= inside == 0 and res <= ALIGN_MAX
    print(line)
print('Ergebnis:', 'keine Stützen in Hohlräumen' if ok else 'STÜTZEN IN HOHLRÄUMEN oder Sperren fehlen')
sys.exit(0 if ok else 1)
