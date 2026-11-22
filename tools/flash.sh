#!/bin/sh
# Flasht die gebaute Firmware (build/) aufs Board:  tools/flash.sh   (Port: PORT=/dev/ttyACM0)
# Nutzt esptool aus .venv/, sonst aus dem PATH. Unter Linux braucht der Benutzer Zugriff auf den Port
# (Gruppe dialout bzw. uucp) - oder mit pkexec/sudo starten.
set -e
DIR="$(cd "$(dirname "$0")/.." && pwd)"
PORT=${PORT:-/dev/ttyACM0}
ESPTOOL=$DIR/.venv/bin/esptool
[ -x "$ESPTOOL" ] || ESPTOOL=$(command -v esptool || command -v esptool.py || true)
[ -n "$ESPTOOL" ] || { echo "esptool fehlt: pip install esptool"; exit 2; }
cd "$DIR/build"
"$ESPTOOL" --chip esp32c6 --port "$PORT" -b 921600 write_flash $(cat flash_args | tr '\n' ' ')
