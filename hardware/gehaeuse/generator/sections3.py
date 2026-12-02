import sys, pickle, numpy as np
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from matplotlib.path import Path
from matplotlib.patches import PathPatch
from manifold3d import Manifold, Mesh
d = pickle.load(open(sys.argv[1], 'rb'))
COL = {'black': '#151515', 'caramel': '#ae835b', 'white': '#f0f0f0', 'brown': '#7d6556', 'beige': '#f7e6de',
       'glasses': '#3050c0', 'cradle': '#20a050'}
mk = lambda vf: Manifold(Mesh(vert_properties=vf[0].astype(np.float32), tri_verts=vf[1].astype(np.uint32)))
M = []
for grp in ('head', 'body'):
    for c, vf in d[grp].items(): M.append((c, mk(vf)))
M.append(('glasses', mk(d['glasses']).transform(d['loc2world'])))
M.append(('cradle', mk(d['cradle']).transform(d['cr2world'])))
for nm, st in d.get('stuecke', {}).items():          # Steckteile in Einbaulage (Taschen, Stifte, Bohrungen)
    M.append((st['color'], mk(st['mesh'])))
def plot_sec(ax, rot, h, title, xl, yl):
    for c, m in M:
        mm = m.rotate(rot) if rot else m
        polys = mm.slice(h).to_polygons()
        if not polys: continue
        verts, codes = [], []
        for poly in polys:
            verts += list(poly) + [poly[0]]; codes += [Path.MOVETO] + [Path.LINETO] * (len(poly) - 1) + [Path.CLOSEPOLY]
        ax.add_patch(PathPatch(Path(verts, codes), fc=COL[c], ec='k', lw=0.3, alpha=0.9))
    ax.set_xlim(*xl); ax.set_ylim(*yl); ax.set_aspect('equal'); ax.set_title(title); ax.grid(alpha=.3)
zc = d['z_cut']
fig, axs = plt.subplots(2, 4, figsize=(26, 13))
plot_sec(axs[0, 0], [0, 90, 0], 0.0, 'x=0 (horiz z, vert y)', (-5, 140), (-45, 35))
plot_sec(axs[0, 1], [0, 90, 0], -3.0, 'x=3: USB-Kassette (horiz z, vert y)', (0, 40), (-5, 32))
plot_sec(axs[0, 2], None, 12 + 6.0, 'z=18: USB-Rastarme oben', (-25, 30), (-5, 32))
plot_sec(axs[0, 3], None, 12 + 3.0, 'z=15: Platinennut der Halbschalen', (-25, 30), (-5, 32))
plot_sec(axs[1, 0], [0, 90, 0], -1.0, 'x=1: Halszapfen', (50, 80), (-20, 10))
plot_sec(axs[1, 1], None, zc + 7.5, f'z={zc + 7.5}: Zapfen-Wulst', (-20, 20), (-20, 15))
plot_sec(axs[1, 2], [0, 90, 0], 0.0, 'x=0: Brille Rastnasen', (78, 115), (-40, -10))
plot_sec(axs[1, 3], None, 1.0, 'z=1 Boden (geschlossen)', (-45, 45), (-45, 35))
plt.tight_layout(); plt.savefig(sys.argv[2], dpi=55)
