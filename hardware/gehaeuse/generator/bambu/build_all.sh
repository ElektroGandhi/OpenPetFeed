#!/bin/sh
# Baut die Bambu-Studio-Projekte (P1S; je Farbe eine Platte; PRINTERS="X1C A1" für andere) aus den exportierten Teilen, slict und prüft sie:
# Farben je Objekt (objcheck.py), keine Stützen in geschlossenen Hohlräumen (support_check.py).
#   BAMBU_WORK=<Ordner mit squashfs-root/ des Bambu-Studio-AppImage>  sh bambu/build_all.sh <export-ordner> <ziel-ordner>
#   <export-ordner>: Ausgabe von export3.py (stl/, sperre/)   <ziel-ordner>: z. B. ../3mf
set -e
here=$(cd "$(dirname "$0")" && pwd)
B=${BAMBU_WORK:-$HOME/bambu-work}
OUT=$(cd "$1" && pwd)
DST=$(cd "$2" && pwd)
PY=${PYTHON:-python3}
[ -x "$B/squashfs-root/bin/bambu-studio" ] || { echo "Bambu Studio fehlt: AppImage nach $B entpacken (--appimage-extract)"; exit 2; }
[ -f "$B/stubs/libwebkit2gtk-4.1.so.0" ] || BAMBU_WORK="$B" sh "$here/make_stubs.sh"
BAMBU_WORK="$B" $PY "$here/flatten_presets.py" > /dev/null   # immer: Filamentfarben stehen in COLORS
export LD_LIBRARY_PATH="$B/squashfs-root/bin:$B/stubs" LC_ALL=C
rc=0
# eine Druckplatte je Farbe (export3.py: <export-ordner>/platten/<farbe>/stl), je Drucker ein Projekt
for plate in "$OUT"/platten/*/; do
    farbe=$(basename "$plate"); farbe_f=${farbe%%_*}   # "schwarz_usb" = eigene Platte, Filament schwarz
    for p in ${PRINTERS:-P1S}; do   # nur noch der P1S (Projektentscheidung 26.11.2026)
        echo "== $p $farbe"
        w="$B/cli_${p}_$farbe"; f="$B/fin_${p}_$farbe"
        rm -rf "$w" "$f"
        mkdir -p "$f"
        BAMBU_WORK="$B" $PY "$here/make_project.py" "$plate/stl" "$p" "$w" "$plate/sperre" "$farbe_f" > "$B/mk_${p}_$farbe.log" 2>&1
        $PY "$here/fix_project.py" "$w/Milow_${p}_roh.3mf" "$B/in_${p}_$farbe.3mf" > /dev/null
        "$B/squashfs-root/bin/bambu-studio" --datadir "$B/data" --debug 2 --slice 0 --outputdir "$f" \
            --export-3mf "Milow_${p}_$farbe.3mf" "$B/in_${p}_$farbe.3mf" > "$f.log" 2>&1 || true
        $PY - "$f/result.json" <<'PY' || rc=1
import json, sys
r = json.load(open(sys.argv[1])); pl = r['sliced_plates'][0]
print('   Slicen:', r['error_string'] or 'ok', '| Farbwechsel', pl.get('filament_change_times'),
      '| Filament g', [round(f['total_used_g']) for f in pl['filaments']], f"| Druckzeit {pl['total_predication'] / 3600:.1f} h")
sys.exit(1 if r['return_code'] else 0)
PY
        if [ -e "$w/misch" ]; then $PY "$here/objcheck.py" "$f/plate_1.gcode" "$f/Milow_${p}_$farbe.3mf"
        else $PY "$here/objcheck.py" "$f/plate_1.gcode" "$f/Milow_${p}_$farbe.3mf" "$farbe_f"; fi
        if [ -d "$plate/sperre" ]; then $PY "$here/support_check.py" "$f/plate_1.gcode" "$f/Milow_${p}_$farbe.3mf" || rc=1; fi
        cp "$f/Milow_${p}_$farbe.3mf" "$DST/"
    done
done
exit $rc
