#!/bin/sh
# Builds and runs the display simulator: ./run.sh [outdir]   (needs gcc, zlib and the LVGL sources that
# "idf.py build" downloads to managed_components/lvgl__lvgl)
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out=${1:-$root/build/display_sim/bilder}
lvgl=$root/managed_components/lvgl__lvgl
[ -d "$lvgl/src" ] || { echo "LVGL fehlt: erst 'idf.py build' (lädt managed_components)"; exit 2; }
obj=$root/build/display_sim/obj
mkdir -p "$obj" "$out"
CF="-O1 -w -DLV_CONF_INCLUDE_SIMPLE -I$here -I$lvgl -I$lvgl/src"
# LVGL once (cached object files)
find "$lvgl/src" -name '*.c' | while read -r f; do
    o=$obj/$(echo "${f#$lvgl/}" | tr / _ | sed 's/\.c$/.o/')
    [ -f "$o" ] || echo "$f $o"
done | xargs -r -n 2 -P "$(nproc)" sh -c 'gcc '"$CF"' -c "$0" -o "$1"'
gcc -O1 -g -rdynamic -Wall -Wno-unused-function -DLV_CONF_INCLUDE_SIMPLE -I"$here" -I"$here/stubs" -I"$lvgl" -I"$root/main" \
    "$here/display_sim.c" "$root/main/eye_draw.c" "$root/main/catstats.c" "$obj"/*.o -lz -lm -o "$root/build/display_sim/display_sim"
"$root/build/display_sim/display_sim" "$out"
