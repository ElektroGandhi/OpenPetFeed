#!/bin/sh
# Rendert die fertigen Projekte mit Bambu Studios eigener 3D-Ansicht - ohne Bildschirm, über OSMesa - und setzt
# daraus ein Übersichtsbild zusammen (7 Kameraansichten je Drucker).
#   BAMBU_WORK=<ordner>  sh bambu/render_views.sh <3mf-ordner> <bild.png>
# Braucht $BAMBU_WORK/gl/libOSMesa.so.8 (z. B. aus dem Debian-Paket libosmesa6) und baut die GLX-Brücke selbst.
set -e
here=$(cd "$(dirname "$0")" && pwd)
B=${BAMBU_WORK:-$HOME/bambu-work}
DIR=$(cd "$1" && pwd)
PNG=$2
PY=${PYTHON:-python3}
GL=$B/gl
[ -f "$GL/libOSMesa.so.8" ] || { echo "libOSMesa.so.8 fehlt in $GL"; exit 2; }
[ -f "$GL/libglxshim.so" ] || gcc -shared -fPIC -o "$GL/libglxshim.so" "$here/glxshim.c" -L"$GL" -l:libOSMesa.so.8 -ldl
export LD_LIBRARY_PATH="$B/squashfs-root/bin:$B/stubs:$GL" LC_ALL=C
# glfw (Fensterbibliothek von Bambu Studio) braucht beim Start eine Anzeige, gerendert wird trotzdem mit OSMesa.
# Bambu Studio 02.09 verlangt dabei eine Wayland-Sitzung (in einer reinen X-/RDP-Sitzung: "Wayland: Failed to
# connect to display", dann entsteht kein Bild).
[ -n "$WAYLAND_DISPLAY" ] || { echo "keine Wayland-Sitzung (WAYLAND_DISPLAY leer): Bambu Studio kann so kein Bild rendern"; exit 2; }
for p in ${PRINTERS:-X1C P1S A1}; do
    for v in 0 1 2 3 10 11 12; do
        o="$B/render_$p/v$v"
        rm -rf "$o"; mkdir -p "$o"
        LD_PRELOAD="$GL/libglxshim.so $GL/libOSMesa.so.8" "$B/squashfs-root/bin/bambu-studio" --datadir "$B/data" \
            --export-png 0 --camera-view "$v" --outputdir "$o" "$DIR/CoolCat_DisplayHub_$p.3mf" > "$o/log" 2>&1 || true
    done
done
$PY - "$B" "$PNG" ${PRINTERS:-X1C P1S A1} <<'PY'
import sys, glob, numpy as np
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
B, out, printers = sys.argv[1], sys.argv[2], sys.argv[3:]
V = [(0, 'Iso'), (1, 'Oben/Vorne'), (2, 'Links'), (3, 'Rechts'), (10, 'Iso 1'), (11, 'Iso 2'), (12, 'Iso 3')]
fig, axs = plt.subplots(len(printers), len(V), figsize=(2.6 * len(V), 2.6 * len(printers) + 0.6))
axs = np.atleast_2d(axs)
for r, p in enumerate(printers):
    for c, (v, t) in enumerate(V):
        ax = axs[r, c]; ax.axis('off'); ax.set_title(f'{p} – {t}', fontsize=9)
        f = glob.glob(f'{B}/render_{p}/v{v}/*.png')
        if f:
            im = plt.imread(f[0])
            if im.shape[-1] == 4:   # transparent background -> white, crop to the content
                a = im[..., 3:]; im = im[..., :3] * a + (1 - a)
            ys, xs = np.where(im.mean(-1) < 0.99)
            if len(xs): im = im[max(ys.min() - 8, 0):ys.max() + 8, max(xs.min() - 8, 0):xs.max() + 8]
            ax.imshow(im)
fig.suptitle('Bambu Studio – eigene 3D-Darstellung der fertigen Projektdateien', fontsize=12)
plt.tight_layout(); plt.savefig(out, dpi=90)
print('Bild:', out)
PY
