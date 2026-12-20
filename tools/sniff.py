#!/usr/bin/env python3
"""Read the C6 sniffer over USB, log raw frames and print a decoded view.

Usage:
    python3 tools/sniff.py [--port /dev/ttyACM0] [--out captures/]
    python3 tools/sniff.py --replay captures/2026-11-20_1930.log

Every line from the firmware ("F <ms> <ch> <rssi> <lqi> <hex>") is stored
unchanged in a timestamped log, so captures can be re-decoded later when we
learn more about the protocol.

Type a note + Enter while it runs (e.g. "tara gedrueckt") to put a marker
into the log; that is how we line up app actions with radio frames.
"""
import argparse
import datetime as dt
import os
import sys
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surepet as sp  # noqa: E402

SHOW_ALL = False   # set by --all: also print foreign (e.g. Zigbee) frames


def parse_mac(d: bytes):
    """Minimal IEEE 802.15.4 MAC header parser. Returns dict or None."""
    if len(d) < 3:
        return None
    fcf = d[0] | d[1] << 8
    h = {"type": fcf & 7, "panc": bool(fcf >> 6 & 1),
         "dam": fcf >> 10 & 3, "sam": fcf >> 14 & 3, "seq": d[2]}
    alen = {0: 0, 2: 2, 3: 8}   # mode 1 is reserved: not a valid 802.15.4 frame
    if h["dam"] not in alen or h["sam"] not in alen:
        return None
    p = 3
    h["dpan"] = h["span"] = None
    h["dst"] = h["src"] = b""
    if h["dam"]:
        h["dpan"] = int.from_bytes(d[p:p + 2], "little"); p += 2
        h["dst"] = d[p:p + alen.get(h["dam"], 0)][::-1]; p += alen.get(h["dam"], 0)
    if h["sam"]:
        if not (h["panc"] and h["dam"]):
            h["span"] = int.from_bytes(d[p:p + 2], "little"); p += 2
        else:
            h["span"] = h["dpan"]
        h["src"] = d[p:p + alen.get(h["sam"], 0)][::-1]; p += alen.get(h["sam"], 0)
    if p > len(d):
        return None
    h["hdr_len"] = p
    return h


def is_surepet(h, pl: bytes) -> bool:
    if h["dpan"] == sp.SUREPET_PAN or h["span"] == sp.SUREPET_PAN:
        return True
    # PAN may differ per hub: recognise encrypted DATA frames by their header signature
    return len(pl) > 6 and pl[0] == 0x01 and pl[3] == 0x58 and pl[5] ^ sp.KEY[5] == sp.PROTO_ID


foreign_count = 0


def safe_describe(line: str) -> str | None:
    """describe(), but a garbled or unexpected frame only gives a note instead of ending the capture."""
    try:
        return describe(line)
    except (ValueError, KeyError, IndexError) as err:
        return f"          (nicht lesbar: {type(err).__name__}: {err}) {line[:80]}"


def describe(line: str) -> str | None:
    global foreign_count
    if line.startswith("E "):
        return f"          >>> {line[2:]}"
    if line.startswith("T "):
        tx = line.split()
        if len(tx) < 3:
            return None      # line garbled by interleaved serial output
        _, ms, hexdata = tx[:3]
        line = f"F {ms} - TX 0 {hexdata}"
    parts = line.split()
    if len(parts) != 6 or parts[0] != "F":
        return line
    ms, ch, rssi, _lqi, hexdata = parts[1:]
    try:
        d = bytes.fromhex(hexdata)
    except ValueError:
        return None          # line garbled by interleaved serial output
    h = parse_mac(d)
    if not h:
        return f"{ms:>9} ch{ch} {rssi}dBm  (kein MAC-Header) {hexdata}" if SHOW_ALL else None
    pl = d[h["hdr_len"]:]
    src = h["src"].hex(":") or "-"
    dst = h["dst"].hex(":") or "-"
    if not is_surepet(h, pl):
        foreign_count += 1
        if not SHOW_ALL:
            return None
        pan = f"{h['dpan']:04x}" if h["dpan"] is not None else "----"
        return f"{ms:>9} ch{ch} {rssi:>4}dBm  fremd PAN {pan} {src} -> {dst} len={len(pl)}"
    r = sp.decode_radio(pl)
    where = "  HUB ->" if rssi == "TX" else f"{rssi:>4}dBm"
    out = [f"{ms:>9} ch{ch} {where}  {r['radio']:<9} seq {r.get('seq')}  {src} -> {dst}"]
    if "messages" in r:
        flags = []
        if not r["parity_ok"]:
            flags.append("PARITY FALSCH")
        if not r["len_ok"]:
            flags.append("LAENGE FALSCH")
        out[0] += f"  {r['direction']}" + (f"  [{', '.join(flags)}]" if flags else "")
        for m in r["messages"]:
            out.append("          " + sp.fmt_message(m))
        out.append(f"          raw: {pl.hex(' ')}")
    elif r.get("raw"):
        out.append(f"          {r['raw']}")
    return "\n".join(out)


def run_live(port: str, outdir: str):
    import serial  # pyserial

    os.makedirs(outdir, exist_ok=True)
    path = os.path.join(outdir, dt.datetime.now().strftime("%Y-%m-%d_%H%M%S") + ".log")
    log = open(path, "a", buffering=1)
    print(f"Log: {path}\nNotiz eintippen + Enter = Marker im Log. Strg+C beendet.\n")

    def notes():
        for note in sys.stdin:
            note = note.strip()
            if note:
                stamp = dt.datetime.now().isoformat(timespec="milliseconds")
                log.write(f"N {stamp} {note}\n")
                print(f"---------- MARKER: {note} ----------")

    threading.Thread(target=notes, daemon=True).start()

    s = serial.Serial()
    s.port = port
    s.baudrate = 115200
    s.timeout = 1
    s.dtr = False   # do not reset the board when opening the port
    s.rts = False
    s.open()
    try:
        while True:
            raw = s.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line[:2] in ("F ", "W ", "T ", "E "):
                log.write(f"{dt.datetime.now().isoformat(timespec='milliseconds')} {line}\n")
            if line[:2] in ("F ", "T ", "E "):
                txt = safe_describe(line)
                if txt:
                    print(txt)
            elif line:
                print(f"# {line}")
    except KeyboardInterrupt:
        pass
    finally:
        log.close()
        print(f"\nGespeichert: {path}")


def run_replay(path: str):
    for line in open(path):
        line = line.rstrip("\n")
        if line.startswith("N "):
            print(f"---------- MARKER: {line.split(' ', 2)[2]} ----------")
            continue
        # strip the PC timestamp in front of "F ..."
        idx = max(line.find(" F "), line.find(" T "), line.find(" E "))
        if idx >= 0:
            txt = safe_describe(line[idx + 1:])
            if txt:
                print(txt)
    print(f"\n({foreign_count} fremde Frames ausgeblendet, --all zeigt sie)" if foreign_count and not SHOW_ALL else "")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "captures"))
    ap.add_argument("--replay", metavar="LOG")
    ap.add_argument("--all", action="store_true", help="auch fremde Frames (z. B. Zigbee) zeigen")
    a = ap.parse_args()
    global SHOW_ALL
    SHOW_ALL = a.all
    if a.replay:
        run_replay(a.replay)
    else:
        run_live(a.port, a.out)


if __name__ == "__main__":
    main()
