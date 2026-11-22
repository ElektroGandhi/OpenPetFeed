#!/bin/sh
# Record the board's serial output to captures/<name>.log for <seconds>.
# Usage: tools/capture.sh <name> <seconds>      (run via pkexec if not in group uucp)
# Opening the port resets the board once; the feeder pairing survives (stored in flash).
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"
NAME="${1:-capture}"
SECS="${2:-120}"
OUT="$DIR/captures/$NAME.log"
mkdir -p "$DIR/captures"
"$DIR/.venv/bin/python" -I - "$OUT" "$SECS" <<'EOF'
import datetime, sys, time
import serial
out_path, secs = sys.argv[1], float(sys.argv[2])
s = serial.Serial()
s.port = "/dev/ttyACM0"
s.baudrate = 115200
s.timeout = 0.5
s.dtr = False
s.rts = False
s.open()
end = time.time() + secs
with open(out_path, "w", buffering=1) as out:
    while time.time() < end:
        line = s.readline().decode("ascii", "replace").strip()
        if line:
            out.write(datetime.datetime.now().isoformat(timespec="milliseconds") + " " + line + "\n")
EOF
chown "$(stat -c %U "$DIR")":"$(stat -c %G "$DIR")" "$OUT" 2>/dev/null || true
echo "saved $OUT"
