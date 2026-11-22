import sys, numpy as np
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
sys.path.insert(0, __file__.rsplit('/', 1)[0])
import catsdf as C

def render(az_deg, el_deg, res=360, fn=C.model_preview, extent=78, center=(0, -2, 67)):
    az, el = np.radians(az_deg), np.radians(el_deg)
    # Kamera-Blickrichtung: von az (0 = von vorne, -y)
    fwd = np.array([np.sin(az) * np.cos(el), np.cos(az) * np.cos(el), -np.sin(el)])  # zeigt in die Szene
    fwd = -fwd * -1
    # Kameraposition vor der Katze: Blick in +y bei az=0
    right = np.cross(fwd, [0, 0, 1]); right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    u = np.linspace(-extent, extent, res); v = np.linspace(extent, -extent, res)
    U, V = np.meshgrid(u, v)
    c = np.array(center, float)
    o = c[None] + U.reshape(-1, 1) * right + V.reshape(-1, 1) * up - fwd * 200
    o = o.astype(np.float32); d = np.tile(fwd.astype(np.float32), (len(o), 1))
    t = np.zeros(len(o), np.float32); hit = np.zeros(len(o), bool); alive = np.ones(len(o), bool)
    for it in range(260):
        idx = np.where(alive)[0]
        if len(idx) == 0: break
        pp = o[idx] + d[idx] * t[idx, None]
        s = fn(pp)
        h = s < 0.03
        hit[idx[h]] = True; alive[idx[h]] = False
        t[idx] += np.maximum(s * 0.6, 0.02) * (~h)
        far = t[idx] > 420
        alive[idx[far]] = False
    img = np.ones((len(o), 3)) * np.array([0.93, 0.95, 0.98])
    hi = np.where(hit)[0]
    pp = o[hi] + d[hi] * t[hi, None]
    e = 0.15
    n = np.stack([fn(pp + np.array([e, 0, 0], np.float32)) - fn(pp - np.array([e, 0, 0], np.float32)),
                  fn(pp + np.array([0, e, 0], np.float32)) - fn(pp - np.array([0, e, 0], np.float32)),
                  fn(pp + np.array([0, 0, e], np.float32)) - fn(pp - np.array([0, 0, e], np.float32))], 1)
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    lab = C.color_label(pp)
    # Display-Glas im Pocket dunkelblau
    inpocket = C.display_pocket(pp) < 0.3
    col = np.array([C.RGB[l] for l in lab])
    col[inpocket] = C.RGB['glass']
    u_, w_, n_ = C.to_local_world(pp)
    for ex in (-11.0, 11.0):
        r2 = (u_ - ex) ** 2 + (w_ + 0.5) ** 2
        col[inpocket & (r2 < 7.5 ** 2)] = (0.95, 0.95, 0.9)
        col[inpocket & ((u_ - ex - 1.5) ** 2 + (w_ + 1.5) ** 2 < 4.0 ** 2)] = (0.1, 0.5, 0.2)
        col[inpocket & ((u_ - ex - 1.5) ** 2 + (w_ + 1.5) ** 2 < 2.2 ** 2)] = (0.02, 0.02, 0.02)
    L1 = np.array([-0.4, -0.7, 0.6]); L1 /= np.linalg.norm(L1)
    diff = np.clip(n @ L1, 0, 1)
    amb = 0.35 + 0.25 * np.clip(-(n @ fwd), 0, 1)
    img[hi] = np.clip(col * (amb + 0.6 * diff)[:, None], 0, 1)
    return img.reshape(res, res, 3)

if __name__ == '__main__':
    out = sys.argv[1]
    views = [(0, 8), (35, 12), (90, 5), (180, 10), (215, 25), (0, 60)]
    fig, axs = plt.subplots(2, 3, figsize=(15, 10))
    for ax, (a, e) in zip(axs.flat, views):
        ax.imshow(render(a, e)); ax.set_title(f'az {a} el {e}'); ax.axis('off')
    plt.tight_layout(); plt.savefig(out, dpi=80)
