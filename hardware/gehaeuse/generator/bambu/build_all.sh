#!/bin/sh
# Baut die Bambu-Studio-Projekte (X1C, P1S, A1) aus den exportierten Teilen neu, slict sie und prüft sie:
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
[ -f "$B/proj/machine_X1C.json" ] || BAMBU_WORK="$B" $PY "$here/flatten_presets.py"
export LD_LIBRARY_PATH="$B/squashfs-root/bin:$B/stubs" LC_ALL=C
rc=0
for p in ${PRINTERS:-X1C P1S A1}; do
    echo "== $p"
    rm -rf "$B/cli_$p" "$B/fin_$p"
    mkdir -p "$B/fin_$p"
    BAMBU_WORK="$B" $PY "$here/make_project.py" "$OUT/stl" "$p" "$B/cli_$p" "$OUT/sperre" > "$B/mk_$p.log" 2>&1
    $PY "$here/fix_project.py" "$B/cli_$p/CoolCat_$p.3mf" "$B/in_$p.3mf" > /dev/null
    "$B/squashfs-root/bin/bambu-studio" --datadir "$B/data" --debug 2 --slice 0 --outputdir "$B/fin_$p" \
        --export-3mf "CoolCat_DisplayHub_$p.3mf" "$B/in_$p.3mf" > "$B/fin_$p.log" 2>&1 || true
    $PY - "$B/fin_$p/result.json" <<'PY' || rc=1
import json, sys
r = json.load(open(sys.argv[1])); pl = r['sliced_plates'][0]
print('   Slicen:', r['error_string'] or 'ok', '| Farbwechsel', pl.get('filament_change_times'),
      '| Filament g', [round(f['total_used_g']) for f in pl['filaments']], f"| Druckzeit {pl['total_predication'] / 3600:.1f} h")
sys.exit(1 if r['return_code'] else 0)
PY
    $PY "$here/objcheck.py" "$B/fin_$p/plate_1.gcode" "$B/fin_$p/CoolCat_DisplayHub_$p.3mf"
    $PY "$here/support_check.py" "$B/fin_$p/plate_1.gcode" "$B/fin_$p/CoolCat_DisplayHub_$p.3mf" || rc=1
    cp "$B/fin_$p/CoolCat_DisplayHub_$p.3mf" "$DST/"
done
exit $rc
