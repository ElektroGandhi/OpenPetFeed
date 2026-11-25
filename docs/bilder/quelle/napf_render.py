"""Rendert den Futterautomaten, den OpenCatFeed anbindet (Nachbildung nach Herstellermaßen und Produktfotos,
ohne Marke und Logo), mit Blender:
  blender -b -P docs/bilder/quelle/napf_render.py -- docs/bilder/napf.png
Maße in cm: 32 tief x 23 breit x 20 hoch. Flache Wanne (vorn Matte, hinten Schale unter dem durchsichtigen Deckel,
der nach hinten hochklappt), darüber ein breites Ringband (Chip-Leser), das von den vorderen Ecken um ~45° nach
hinten geneigt aufsteigt, seitlich durchsichtige Scheiben. Taste und zwei LEDs hinten. Katze kommt von vorn (-y)."""
import bpy, bmesh, sys, math, random
from mathutils import Vector
out = sys.argv[sys.argv.index('--') + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

def hx(h): return tuple((int(h[i:i+2], 16) / 255) ** 2.2 for i in (1, 3, 5))
def mat(name, h, rough=0.5, trans=0.0, metal=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*hx(h), 1); b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    if trans: b.inputs['Transmission Weight'].default_value = trans; b.inputs['IOR'].default_value = 1.49
    return m
M_WHITE = mat('weiss', '#F4F4F2', 0.32)
M_MAT = mat('matte', '#B9BDB6', 0.85)
M_CLEAR = mat('klar', '#E8EEF2', 0.04, trans=0.95)
M_FRAME = mat('rahmen', '#9AA0A5', 0.35)
M_BOWL = mat('schale', '#3B3F44', 0.35)
M_KIB = mat('trocken', '#8A5A33', 0.7)
M_WET = mat('nass', '#9E5A40', 0.3)
M_BTN = mat('taste', '#E6E7E8', 0.3)
M_LED = mat('led', '#9AA0A5', 0.3)
M_FLOOR = mat('boden', '#F2EDE6', 0.9)

def link(bm, name, m):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); o.data.materials.append(m); return o
def act(o):
    for x in bpy.context.selected_objects: x.select_set(False)
    bpy.context.view_layer.objects.active = o; o.select_set(True)
def finish(o, bw, seg=5, ang=40):
    act(o)
    if bw:
        md = o.modifiers.new('bv', 'BEVEL'); md.width = bw; md.segments = seg
        md.limit_method = 'ANGLE'; md.angle_limit = math.radians(ang)
    bpy.ops.object.shade_auto_smooth(angle=math.radians(35)); return o
def rrect_pts(x0, x1, y0, y1, r, n=12):
    pts = []
    for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n); pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts
def prism_z(name, pts, z0, z1, m, bw=0.0):
    bm = bmesh.new(); a = [bm.verts.new((x, y, z0)) for x, y in pts]; b = [bm.verts.new((x, y, z1)) for x, y in pts]
    bm.faces.new(a[::-1]); bm.faces.new(b)
    for i in range(len(pts)): bm.faces.new((a[i], a[(i + 1) % len(pts)], b[(i + 1) % len(pts)], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return finish(link(bm, name, m), bw)
def boolean(o, cutter, op='DIFFERENCE'):
    md = o.modifiers.new('b', 'BOOLEAN'); md.object = cutter; md.operation = op; md.solver = 'EXACT'
    act(o); bpy.ops.object.modifier_apply(modifier=md.name); bpy.data.objects.remove(cutter)

W2, Y0, Y1 = 11.5, -16.0, 16.0
# ---------------------------------------------------------------- Wanne
# Unterteil (ganze Länge, 2,6 hoch) + hinterer Block mit Schalenmulde (5,8 hoch)
tray = prism_z('Wanne', rrect_pts(-W2, W2, Y0, Y1, 3.2), 0.25, 2.6, M_WHITE)
boolean(tray, prism_z('Hinten', rrect_pts(-W2, W2, -5.5, Y1, 3.2), 0.0, 5.8, M_WHITE), 'UNION')
boolean(tray, prism_z('unten', rrect_pts(-30, 30, -30, 30, 1), -2, 0.25, M_WHITE))
act(tray); md = tray.modifiers.new('bv', 'BEVEL'); md.width = 0.7; md.segments = 6; md.limit_method = 'ANGLE'; md.angle_limit = math.radians(60)
bpy.ops.object.modifier_apply(modifier='bv')
rear = tray
# flache Kante der Mattenfläche: Matte leicht vertieft, Rand ringsum
boolean(tray, prism_z('mulde', rrect_pts(-W2 + 1.3, W2 - 1.3, Y0 + 1.3, -4.0, 1.8), 2.1, 4.0, M_WHITE))
boolean(rear, prism_z('schalenmulde', rrect_pts(-9.6, 9.6, -4.4, 9.8, 2.6), 4.4, 7.0, M_WHITE))
for o in (tray,): act(o); bpy.ops.object.shade_auto_smooth(angle=math.radians(35))
prism_z('Matte', rrect_pts(-W2 + 1.45, W2 - 1.45, Y0 + 1.45, -4.2, 1.6), 2.1, 2.25, M_MAT, 0.08)
# Stirnseite des hinteren Blocks zur Matte: leicht geneigt (wie beim Original)
# ---------------------------------------------------------------- Schale (geteilt) mit Futter
def halbschale(cx, m):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=1, location=(cx, 2.7, 5.6))
    s = bpy.context.object; s.scale = (4.3, 6.4, 2.6); bpy.ops.object.transform_apply(scale=True)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(cx, 2.7, 10.6)); c = bpy.context.object; c.scale = (20, 20, 10)
    boolean(s, c)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=1, location=(cx, 2.7, 5.62))
    i = bpy.context.object; i.scale = (3.8, 5.9, 2.1); bpy.ops.object.transform_apply(scale=True); boolean(s, i)
    s.data.materials.clear(); s.data.materials.append(m); act(s); bpy.ops.object.shade_auto_smooth(angle=math.radians(60)); return s
prism_z('Schalenrand', rrect_pts(-9.4, 9.4, -4.2, 9.6, 2.4), 5.3, 5.75, M_BOWL, 0.15)
boolean(bpy.data.objects['Schalenrand'], prism_z('loch', rrect_pts(-8.9, 8.9, -3.7, 9.1, 2.0), 4.0, 7.0, M_BOWL))
halbschale(-4.45, M_BOWL); halbschale(4.45, M_BOWL)
random.seed(4)
for i in range(90):
    a = random.random() * 2 * math.pi; r = math.sqrt(random.random())
    x = -4.45 + math.cos(a) * r * 3.0; y = 2.7 + math.sin(a) * r * 4.9
    z = 4.6 + 0.9 * (1 - r * r) + random.random() * 0.3
    bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, radius=0.45, location=(x, y, z))
    k = bpy.context.object; k.scale = (1, 1, 0.7); k.data.materials.append(M_KIB); bpy.ops.object.shade_smooth()
bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=1, location=(4.45, 2.7, 4.6))
w = bpy.context.object; w.scale = (3.2, 5.2, 1.1); w.data.materials.append(M_WET); bpy.ops.object.shade_smooth()
d = w.modifiers.new('d', 'DISPLACE'); t = bpy.data.textures.new('n', 'CLOUDS'); t.noise_scale = 0.5; d.texture = t; d.strength = 0.35
# ---------------------------------------------------------------- Deckel: durchsichtig mit grauem Rahmen, hinten hochgeklappt
lid = prism_z('Deckel', rrect_pts(-9.6, 9.6, 0.0, 12.0, 2.4), 0.0, 0.35, M_CLEAR, 0.1)
fr = prism_z('Deckelrahmen', rrect_pts(-9.9, 9.9, -0.3, 12.3, 2.6), 0.0, 0.6, M_FRAME, 0.15)
boolean(fr, prism_z('rl', rrect_pts(-8.9, 8.9, 0.7, 11.3, 1.8), -1, 2, M_FRAME))
for o in (lid, fr):   # Drehachse hinten (y = 10), ~80° hochgeklappt
    o.location = (0, 10.6, 5.8); o.rotation_euler = (math.radians(-96), 0, 0)
    for v in o.data.vertices: v.co.y -= 12.0
# ---------------------------------------------------------------- Ringband (Chip-Leser): U-Form in einer um 45° geneigten Ebene
TILT = math.radians(47)
ORG = Vector((0, -13.6, 2.2))                       # Fußpunkt der Beine (vordere Ecken)
EV = Vector((0, math.cos(TILT), math.sin(TILT)))    # in der Ebene nach hinten oben
EN = Vector((0, -math.sin(TILT), math.cos(TILT)))   # Normale der Ebene (Banddicke)
def plane(u, v, n): return ORG + Vector((u, 0, 0)) + EV * v + EN * n
A, L, R, T, DEP = 10.3, 24.0, 8.5, 1.5, 4.6        # halbe Spannweite (Mitte Band), Länge, Eckradius, Stärke, Tiefe
path = []
for i in range(10): path.append((-A, (L - R) * i / 9, (-1, 0)))
for i in range(1, 25):
    a = math.pi - math.pi / 2 * i / 24; path.append((-A + R + R * math.cos(a), L - R + R * math.sin(a), (math.cos(a), math.sin(a))))
for i in range(1, 9): path.append((-(A - R) + 2 * (A - R) * i / 9, L, (0, 1)))
for i in range(0, 25):
    a = math.pi / 2 - math.pi / 2 * i / 24; path.append((A - R + R * math.cos(a), L - R + R * math.sin(a), (math.cos(a), math.sin(a))))
for i in range(1, 10): path.append((A, (L - R) * (1 - i / 9), (1, 0)))
# Beine laufen unten etwas breiter aus (Fuß auf der Wanne)
bm = bmesh.new(); rings = []
for (u, v, (nu, nv)) in path:
    t = T * (1 + 0.9 * max(0, 1 - v / 5.0))
    rings.append([bm.verts.new(plane(u + s * nu * t / 2, v + s * nv * t / 2, n)) for s, n in ((-1, -DEP / 2), (1, -DEP / 2), (1, DEP / 2), (-1, DEP / 2))])
for i in range(len(rings) - 1):
    P, Q = rings[i], rings[i + 1]
    for k in range(4): bm.faces.new((P[k], P[(k + 1) % 4], Q[(k + 1) % 4], Q[k]))
bm.faces.new(rings[0][::-1]); bm.faces.new(rings[-1]); bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
band = finish(link(bm, 'Ringband', M_WHITE), 0.65, 6, 50)
# ---------------------------------------------------------------- Seitenscheiben (durchsichtig) zwischen Band und Wanne
for sx in (-1, 1):
    xs = sx * (A - 0.2)
    p1 = plane(sx * A, 2.5, 0); p2 = plane(sx * A, L - R * 0.55, 0)
    pts = [(p1.y, p1.z), (p2.y, p2.z), (9.2, 9.0), (9.6, 5.7), (-3.0, 5.7), (-5.5, 2.5)]
    bm = bmesh.new(); a = [bm.verts.new((xs - 0.15, y, z)) for y, z in pts]; b = [bm.verts.new((xs + 0.15, y, z)) for y, z in pts]
    bm.faces.new(a); bm.faces.new(b[::-1])
    for i in range(len(pts)): bm.faces.new((a[i], a[(i + 1) % len(pts)], b[(i + 1) % len(pts)], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); finish(link(bm, 'Scheibe', M_CLEAR), 0.12, 2)
# ---------------------------------------------------------------- Taste und LEDs hinten
for x, r, m in ((2.5, 0.95, M_BTN), (-0.6, 0.38, M_LED), (-2.4, 0.38, M_LED)):   # von hinten: Taste links, LEDs rechts
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=r, depth=0.3, location=(x, Y1 + 0.05, 3.2), rotation=(math.radians(90), 0, 0))
    o = bpy.context.object; o.data.materials.append(m); finish(o, 0.08, 2)
# ---------------------------------------------------------------- Boden, Licht, Kamera
bpy.ops.mesh.primitive_plane_add(size=800, location=(0, 0, 0)); bpy.context.object.data.materials.append(M_FLOOR)
wo = bpy.data.worlds.new('w'); sc.world = wo; wo.use_nodes = True
wo.node_tree.nodes['Background'].inputs['Color'].default_value = (*hx('#FBF7F1'), 1)
wo.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.7
def area(loc, power, size, target=(0, 0, 6)):
    bpy.ops.object.light_add(type='AREA', location=loc); l = bpy.context.object; l.data.energy = power; l.data.size = size
    e = bpy.data.objects.new('t', None); sc.collection.objects.link(e); e.location = target
    c = l.constraints.new('TRACK_TO'); c.target = e; c.track_axis = 'TRACK_NEGATIVE_Z'; c.up_axis = 'UP_Y'
area((-55, -60, 80), 55000, 50); area((65, -30, 40), 14000, 40); area((10, 70, 60), 12000, 45)
CAM = (-46, -64, 40) if len(sys.argv) < sys.argv.index('--') + 3 else tuple(float(v) for v in sys.argv[sys.argv.index('--') + 2].split(','))
bpy.ops.object.camera_add(location=CAM); cam = bpy.context.object; sc.camera = cam; cam.data.lens = 62
e = bpy.data.objects.new('ziel', None); sc.collection.objects.link(e); e.location = (0.0, -0.5, 8.0)
c = cam.constraints.new('TRACK_TO'); c.target = e; c.track_axis = 'TRACK_NEGATIVE_Z'; c.up_axis = 'UP_Y'
sc.render.engine = 'CYCLES'; sc.cycles.samples = 192; sc.cycles.use_denoising = True
# GPU (OptiX) einschalten: read_factory_settings setzt die Blender-Einstellung sonst auf CPU zurück
cp = bpy.context.preferences.addons['cycles'].preferences
try:
    cp.compute_device_type = 'OPTIX'; cp.get_devices()
    for d in cp.devices: d.use = d.type == 'OPTIX'
    if any(d.type == 'OPTIX' for d in cp.devices): sc.cycles.device = 'GPU'
except TypeError:
    pass
print('Render-Gerät:', sc.cycles.device)
sc.render.resolution_x, sc.render.resolution_y = 1400, 1100
sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
print('gerendert', out)
