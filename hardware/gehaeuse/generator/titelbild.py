"""Titelbild für die README: Milow (3D-Modell, Augen vom Firmware-Renderer in der Brille) und die App auf dem Handy.
   python titelbild.py <ppm-ordner von tools/eye_preview.c> <app-screenshot.png> <bild.png>"""
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFilter
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from augen_im_gehaeuse import render_mit_augen

ppm_dir, shot, out = sys.argv[1:4]
H = 820
WIDTH = 1280
canvas = Image.new('RGB', (WIDTH, H), (251, 245, 236))
# leichte Pfotenspuren im Hintergrund (wie in der App)
paws = Image.new('RGBA', canvas.size, (0, 0, 0, 0)); d = ImageDraw.Draw(paws)
rng = np.random.default_rng(7)
for _ in range(26):
    x, y, s = rng.uniform(0, WIDTH), rng.uniform(0, H), rng.uniform(0.7, 1.3)
    c = (232, 135, 58, 26)
    d.ellipse([x - 14 * s, y, x + 14 * s, y + 22 * s], fill=c)
    for dx, dy in ((-16, -8), (-6, -18), (6, -18), (16, -8)):
        d.ellipse([x + dx * s - 6 * s, y + dy * s - 6 * s, x + dx * s + 6 * s, y + dy * s + 6 * s], fill=c)
canvas.paste(paws, (0, 0), paws)

# Milow, schräg von vorn, ganzer Kater
img = render_mit_augen(f'{ppm_dir}/1_voll.ppm', az=22, el=8, res=900, extent=80, center=(0, -2, 66))
rgb = (np.clip(img, 0, 1) * 255).astype(np.uint8)
bg = np.all(np.abs(img - np.array([0.93, 0.95, 0.98])) < 0.004, axis=-1)
alpha = Image.fromarray(np.where(bg, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8))
cat = Image.fromarray(rgb).convert('RGBA'); cat.putalpha(alpha)
bbox = alpha.point(lambda v: 255 if v > 10 else 0).getbbox(); cat = cat.crop(bbox)
cat = cat.resize((int(cat.width * (H - 70) / cat.height), H - 70), Image.LANCZOS)
shadow = Image.new('RGBA', canvas.size, (0, 0, 0, 0)); sd = ImageDraw.Draw(shadow)
cx = 70 + cat.width // 2
sd.ellipse([cx - cat.width * 0.42, H - 62, cx + cat.width * 0.42, H - 22], fill=(120, 70, 20, 60))
canvas.paste(shadow.filter(ImageFilter.GaussianBlur(10)), (0, 0), shadow.filter(ImageFilter.GaussianBlur(10)))
canvas.paste(cat, (70, 30), cat)

# Handy mit der App
app = Image.open(shot).convert('RGB')
ph_h = H - 90; ph_w = int(ph_h * app.width / app.height)
app = app.resize((ph_w, ph_h), Image.LANCZOS)
frame = Image.new('RGBA', (ph_w + 36, ph_h + 36), (0, 0, 0, 0)); fd = ImageDraw.Draw(frame)
fd.rounded_rectangle([0, 0, ph_w + 35, ph_h + 35], radius=58, fill=(28, 28, 32, 255))
mask = Image.new('L', (ph_w, ph_h), 0); ImageDraw.Draw(mask).rounded_rectangle([0, 0, ph_w - 1, ph_h - 1], radius=42, fill=255)
frame.paste(app, (18, 18), mask)
px = WIDTH - frame.width - 90
sh = Image.new('RGBA', canvas.size, (0, 0, 0, 0)); ImageDraw.Draw(sh).rounded_rectangle([px + 10, 52, px + frame.width + 10, 52 + frame.height], radius=58, fill=(80, 50, 20, 70))
sh = sh.filter(ImageFilter.GaussianBlur(16)); canvas.paste(sh, (0, 0), sh)
canvas.paste(frame, (px, 36), frame)
canvas.save(out, optimize=True)
print(out, canvas.size)
