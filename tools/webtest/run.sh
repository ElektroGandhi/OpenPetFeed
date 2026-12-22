#!/bin/sh
# Alle Web-App-Tests gegen den Board-Mock. Braucht python3, node und playwright-core + Chromium:
#   CHROME=<chrome-headless-shell>  OCF_NODE_MODULES=<Ordner mit node_modules/playwright-core>  (oder npm i hier)
#   ./run.sh                    alle Tests
#   ./run.sh docs/app           dazu die Screenshots für die Doku (screenshots.mjs: Milow, Beispieldaten)
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
[ -n "$CHROME" ] || CHROME=$(ls -d "$HOME"/.cache/ms-playwright/chromium_headless_shell-*/chrome-headless-shell-linux64/chrome-headless-shell 2>/dev/null | tail -1)
[ -x "$CHROME" ] || { echo "CHROME (chrome-headless-shell) nicht gefunden"; exit 2; }
shots=${1:+$(cd "$1" && pwd)}
img=$(mktemp -d)/katze.png
python3 - "$img" <<'PY'
import sys, struct, zlib
# test picture (PNG; the app converts it to JPEG and the 96x96 thumbnail like a phone photo)
w, h = 320, 240
raw = b''.join(b'\0' + b''.join(bytes([x * 255 // w, y * 255 // h, 140]) for x in range(w)) for y in range(h))
png = b'\x89PNG\r\n\x1a\n'
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
png += chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')
open(sys.argv[1], 'wb').write(png)
PY
rc=0
echo "== i18n"
node "$root/tools/check_i18n_web.mjs" || rc=1   # every t('…') of the app has its translations
for t in cat migrate app neu tiere gesundheit fuellziel zugang sprache verlauf nachgelegt abruf ausreisser start; do
    port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
    if [ $t = neu ]; then OCF_MOCK_CHIPS=1 python3 "$here/mock_board.py" "$root/web" "$port" & pid=$!
    else python3 "$here/mock_board.py" "$root/web" "$port" & pid=$!; fi
    sleep 0.6
    echo "== $t"
    case $t in
        cat) node "$here/test_cat.mjs" "http://127.0.0.1:$port" "$CHROME" "$img" "$(dirname "$img")" || rc=1 ;;
        migrate) node "$here/test_migrate.mjs" "http://127.0.0.1:$port" "$CHROME" "$img" || rc=1 ;;
        app) node "$here/test_app.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        neu) node "$here/test_neu.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        tiere) node "$here/test_tiere.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        gesundheit) node "$here/test_gesundheit.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        fuellziel) node "$here/test_fuellziel.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        zugang) node "$here/test_zugang.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        sprache) node "$here/test_sprache.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        verlauf) node "$here/test_verlauf.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        nachgelegt) node "$here/test_nachgelegt.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        abruf) node "$here/test_abruf.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        start) node "$here/test_start.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
        ausreisser) node "$here/test_ausreisser.mjs" "http://127.0.0.1:$port" "$CHROME" || rc=1 ;;
    esac
    kill $pid
done
[ -z "$shots" ] || node "$here/screenshots.mjs" "$CHROME" "$shots" || rc=1
exit $rc
