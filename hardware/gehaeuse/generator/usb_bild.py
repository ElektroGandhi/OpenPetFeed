"""Montagebild der USB-Halbschalen: python usb_bild.py ../out/parts3.pkl ../bilder/usb_halbschalen.png"""
import sys, pickle, numpy as np
from manifold3d import Manifold, Mesh
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
d = pickle.load(open(sys.argv[1], 'rb'))
mk = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
def box(x0, x1, y0, y1, z0, z1): return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])
PW, PL, PT, OVH, ZP = d['usb_pcb']; y0 = 1.6 + OVH
pcb = box(-PW / 2, PW / 2, y0, y0 + PL, ZP, ZP + PT); sock = box(-3.75, 3.75, 1.6, 7.1, ZP + PT, ZP + PT + 2.8)
L = mk(d['cradle_l']).translate([-16, 0, 0]); R = mk(d['cradle_r']).translate([16, 0, 0])
fig = plt.figure(figsize=(9, 5.4)); ax = fig.add_subplot(111, projection='3d')
light = np.array([-0.3, -0.8, 0.6]); light /= np.linalg.norm(light)
def add(m, col):
    mm = m.to_mesh(); v = np.asarray(mm.vert_properties)[:, :3]; f = np.asarray(mm.tri_verts); t = v[f]
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    c = np.array(col)[None, :] * (0.3 + 0.7 * np.clip(n @ light, 0, 1))[:, None]
    ax.add_collection3d(Poly3DCollection(t, facecolors=np.clip(c, 0, 1), edgecolor='none'))
add(L, (0.30, 0.30, 0.33)); add(R, (0.30, 0.30, 0.33)); add(pcb, (0.1, 0.5, 0.22)); add(sock, (0.8, 0.8, 0.83))
for i, x in enumerate((-3.8, -1.27, 1.27, 3.8)):          # 4 Kabel, gefaltet
    ys = np.linspace(y0 + PL - 0.8, 34, 40); zs = ZP + PT + 0.6 + 2.5 * np.sin((ys - ys[0]) / 3.2)
    ax.plot(np.full_like(ys, x), ys, zs, color=('#d22', '#111', '#1a1', '#ddd')[i], lw=2.2)
ax.set_xlim(-30, 30); ax.set_ylim(-4, 34); ax.set_zlim(-4, 16); ax.set_box_aspect((60, 38, 20), zoom=1.15)
ax.view_init(elev=28, azim=-118); ax.set_axis_off()
fig.text(0.12, 0.84, 'linke Hälfte', fontsize=11); fig.text(0.76, 0.84, 'rechte Hälfte', fontsize=11)
fig.text(0.36, 0.08, 'Platine 15 × 14 mm, Buchse nach vorn', fontsize=11)
plt.subplots_adjust(0, 0, 1, 1); plt.savefig(sys.argv[2], dpi=110, facecolor='white')
