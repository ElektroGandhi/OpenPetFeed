#!/bin/sh
# Platzhalter für libwebkit2gtk-4.1 / libjavascriptcoregtk-4.1, damit die Bambu-Studio-CLI ohne diese
# Bibliotheken startet (die CLI ruft keine WebKit-Funktion auf). Legt $BAMBU_WORK/stubs/ an.
set -e
B=${BAMBU_WORK:-$HOME/bambu-work}
mkdir -p "$B/stubs"
readelf --dyn-syms -W "$B/squashfs-root/bin/bambu-studio" | awk '$7=="UND"{print $8}' | grep -E "^(webkit_|jsc_|JS[A-Z])" | sed 's/@.*//' | sort -u \
  | awk 'BEGIN{print "/* Platzhalter */"}{print "void* " $1 "(void){return 0;}"}' > "$B/stubs/stub.c"
gcc -shared -fPIC -o "$B/stubs/libwebkit2gtk-4.1.so.0" -Wl,-soname,libwebkit2gtk-4.1.so.0 "$B/stubs/stub.c"
echo 'int __jsc_stub;' > "$B/stubs/e.c"
gcc -shared -fPIC -o "$B/stubs/libjavascriptcoregtk-4.1.so.0" -Wl,-soname,libjavascriptcoregtk-4.1.so.0 "$B/stubs/e.c"
echo "Stubs in $B/stubs"
