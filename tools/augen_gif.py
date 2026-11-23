"""Animiertes GIF der Katzenaugen mit dem echten Firmware-Renderer (main/eye_draw.c):
   python3 tools/augen_gif.py docs/bilder/augen.gif        (braucht gcc, numpy, pillow)
Ablauf: volle Näpfe, Blinzeln, Milow kommt (aufgeregt), zufrieden "^ ^", Augen so weit offen wie der Füllstand,
Nachfüllen - dann von vorn."""
import ctypes, os, subprocess, sys, tempfile, numpy as np
from PIL import Image

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
lib_path = os.path.join(tempfile.mkdtemp(), 'libeye.so')
subprocess.run(['gcc', '-O2', '-shared', '-fPIC', '-I' + root + '/main', root + '/main/eye_draw.c', '-o', lib_path], check=True)
lib = ctypes.CDLL(lib_path)
W_E, H_E = 144, 136                                  # EYED_W, EYED_H
class RGB(ctypes.Structure): _fields_ = [('r', ctypes.c_uint8), ('g', ctypes.c_uint8), ('b', ctypes.c_uint8)]
class Pal(ctypes.Structure): _fields_ = [('top', RGB), ('bot', RGB), ('rim', RGB), ('lid', RGB)]
class St(ctypes.Structure): _fields_ = [(k, ctypes.c_int) for k in ('open', 'pw', 'ph', 'pdx', 'eoy', 'tint', 'happy')]
hx = lambda c: RGB((c >> 16) & 255, (c >> 8) & 255, c & 255)
GREEN = Pal(hx(0xc8f07a), hx(0x5fb83a), hx(0x2f6d22), hx(0x1f3a16))   # wie ui_hub.c
AMBER = Pal(hx(0xffd75e), hx(0xf08a1c), hx(0x9a4c12), hx(0x45280c))
buf = (ctypes.c_uint16 * (W_E * H_E))()

def eye(pal, open_, excited, pdx, eoy, tint, happy):
    c = open_ / 256
    pw = int((19 if excited else 6 + (1 - c) * 8) * 7 / 6)
    ph = int((33 if excited else 38) * 7 / 6)
    lib.eye_draw(buf, ctypes.byref(pal), ctypes.byref(St(int(open_), pw, ph, int(pdx), int(eoy), int(tint), int(happy))), False)
    v = np.frombuffer(buf, np.uint16).reshape(H_E, W_E)
    return np.stack([(v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3], -1).astype(np.uint8)

DT = 0.08                                            # 12,5 Bilder pro Sekunde
def goal(t):
    """Zielzustand zur Zeit t: (open links, open rechts, aufgeregt, zufrieden)"""
    if t < 1.6: return 256, 256, False, False
    if t < 1.85: return 0, 0, False, False           # blinzeln
    if t < 3.0: return 256, 256, False, False
    if t < 5.6: return 256, 256, True, False         # Milow frisst
    if t < 7.0: return 0, 0, False, True             # zufrieden
    if t < 9.4: return 140, 205, False, False        # so weit offen wie die Näpfe voll sind
    return 256, 256, False, False                    # nachgefüllt
frames = []
cur = [256.0, 256.0]; tint = 90.0; hap = 0.0
for i in range(int(10.4 / DT)):
    t = i * DT
    gl, gr, ex, hp = goal(t)
    k = 0.75 if (1.6 <= t < 1.85) else 0.36
    cur = [c + (g - c) * k for c, g in zip(cur, (gl, gr))]
    tint += ((60 if ex else 90) - tint) * 0.4
    hap += ((256 if hp else 0) - hap) * 0.45
    pdx = 8 * np.sin(t * 5.0) if ex else 0
    eoy = 2 * np.sin(t * 11.0) if ex else 0
    scr = np.zeros((172, 320, 3), np.uint8)
    for cx, pal, o, ph in ((160 - 84, GREEN, cur[0], 0.0), (160 + 84, AMBER, cur[1], 0.4)):
        img = eye(pal, o, ex, pdx + (2 * np.sin(t * 5.0 + ph) if ex else 0), eoy, tint, hap)
        scr[18:18 + H_E, cx - W_E // 2:cx + W_E // 2] = img
    frames.append(Image.fromarray(scr).resize((640, 344), Image.NEAREST))
# eine gemeinsame Palette aus mehreren Schlüsselbildern (offen, aufgeregt, zufrieden, halb offen)
key = [frames[int(x / DT)] for x in (1.0, 4.0, 6.4, 8.6)]
stack = Image.new('RGB', (640, 344 * len(key)))
for i, f in enumerate(key): stack.paste(f, (0, 344 * i))
pal_img = stack.quantize(colors=192, method=Image.Quantize.MEDIANCUT)
out = [f.quantize(palette=pal_img, dither=Image.Dither.NONE) for f in frames]
out[0].save(sys.argv[1], save_all=True, append_images=out[1:], duration=int(DT * 1000), loop=0, optimize=True, disposal=1)
print(sys.argv[1], len(out), 'Bilder', os.path.getsize(sys.argv[1]) // 1024, 'KB')
