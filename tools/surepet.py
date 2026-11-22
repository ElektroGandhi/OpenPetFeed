"""SurePet Feeder Connect radio protocol — decoder and encoder.

Sources this is built on (see docs/PROTOKOLL.md for the evidence):
  * mretallack/catfeeder  — radio state machine, captured frames (docs/Protocol.md)
  * plambrechtsen/pethublocal zigsniff README — XOR key, radio payload == cloud message
  * PetHubLocal/pethublocal message.py / generate.py / enums.py — message formats
  * own analysis: parity byte, frame header layout

Radio layer (MAC payload of an IEEE 802.15.4 data frame, PAN 0x3421, channel 15):

    byte 0   radio type   01 DATA, 02 DATA-ACK, 08 BEACON, 09 MORE, 0a END, 13 START, 14 START-ACK
    byte 1   radio sequence number

  For radio type 01 (DATA) the whole payload is XOR'ed with KEY (KEY[0..3] = 0, so
  bytes 0..3 travel in clear). Decrypted layout:

    byte 2   direction    2a = device -> hub ("126" multi-message), 2d = hub -> device ("127" command)
    byte 3   always 58
    byte 4   frame length - 2  (needs key byte 4 = 0x9e, see KEY)
    byte 5   7e           SurePet's modified MiWi protocol id
    6..n-2   body         cloud message, see parse_body()
    n-1      parity       XOR of decrypted bytes [2 .. n-1] (parity included) == 0xB2
"""
from __future__ import annotations

import datetime as _dt
import struct

# Peter Lambrechtsen's key, with byte 4 corrected from 0x9a to 0x9e (as in catfeeder's
# older key): only then header byte 4 decodes to "frame length - 2" for every capture.
KEY = bytes.fromhex(
    "000000009e125a71ba9633f8c7fc4eafce9ee203c3a89ee498822ba00d9bc7bde054d5dd"
    "4ab02ba61a01fa477aec124811273f59ee848b9303903b3acd74678f8305d5ef33df79d5d56e00"
)
# Key 1: feeder firmware 406 after a fresh start (START seq 0); catfeeder NEW_KEY completed from
# own captures 2026-11-20. Bytes 0..41 known (34, 38 uncertain); the rest is unknown (0).
KEY_S0 = bytes.fromhex("0000ead4811ce839bf7826f48172df04f1bfc09d406efe75f4917f7b826aa963d38b0044438eac641a63000000000000000000000000000000000000000000000000000000000000000000")
KEYS = [KEY, KEY_S0]
PARITY_CONST = 0xB2   # XOR of decrypted bytes [2..n-1] incl. parity
DIR_FROM_DEVICE = 0x2A
DIR_FROM_HUB = 0x2D
PROTO_ID = 0x7E
SUREPET_PAN = 0x3421


RADIO_TYPES = {0x01: "DATA", 0x02: "DATA-ACK", 0x08: "BEACON", 0x09: "MORE",
               0x0A: "END", 0x13: "START", 0x14: "START-ACK"}

MSG_TYPES = {0x00: "Ack", 0x01: "Get", 0x07: "SetTime", 0x09: "Config", 0x0B: "DeviceInfo",
             0x0C: "Battery", 0x0D: "ZeroScales", 0x10: "Boot10", 0x11: "Tag",
             0x14: "Custom", 0x16: "Status16", 0x17: "Boot17", 0x18: "Feed"}

CONFIG_SUBTYPES = {0x05: "TrainingMode", 0x0A: "TargetLeft", 0x0B: "TargetRight",
                   0x0C: "BowlCount", 0x0D: "CloseDelay", 0x12: "Set12",
                   0x14: "CustomMode", 0x17: "ZeroLeftAbs", 0x18: "ZeroRightAbs"}

FEEDER_ACTIONS = {0: "Animal_Open", 1: "Animal_Closed", 2: "Intruder_Closed",
                  4: "Manual_Open", 5: "Manual_Closed", 6: "Zero_Both"}

CLOSE_DELAY = {"fast": 0, "normal": 4000, "slow": 20000}


# ---------------------------------------------------------------- radio layer
def crypt(payload: bytes) -> bytes:
    """XOR with KEY. Symmetric: encrypts and decrypts."""
    if len(payload) > len(KEY):
        raise ValueError(f"frame of {len(payload)} bytes is longer than the known key ({len(KEY)})")
    return bytes(b ^ KEY[i] for i, b in enumerate(payload))


def _xor(data: bytes) -> int:
    x = 0
    for b in data:
        x ^= b
    return x


def parity_ok(plain: bytes) -> bool:
    return _xor(plain[2:]) == PARITY_CONST


def build_data(seq: int, body: bytes, direction: int = DIR_FROM_HUB) -> bytes:
    """Build an encrypted radio DATA payload (what goes into the 802.15.4 MAC payload)."""
    n = 6 + len(body) + 1
    plain = bytes([0x01, seq & 0xFF, direction, 0x58, (n - 2) & 0xFF, PROTO_ID]) + body
    plain += bytes([PARITY_CONST ^ _xor(plain[2:])])
    return crypt(plain)


def decode_radio(payload: bytes) -> dict:
    """Decode one MAC payload. Returns a dict; 'messages' for DATA frames."""
    if not payload:
        return {"radio": "EMPTY"}
    r = {"radio": RADIO_TYPES.get(payload[0], f"0x{payload[0]:02x}"),
         "seq": payload[1] if len(payload) > 1 else None}
    if payload[0] != 0x01 or len(payload) < 8:
        r["raw"] = payload[2:].hex(" ")
        return r
    plain = None
    for k_idx, k in enumerate(KEYS):
        if len(payload) > len(k):
            continue
        cand = bytes(b ^ k[i] for i, b in enumerate(payload))
        if cand[2] in (DIR_FROM_DEVICE, DIR_FROM_HUB) and cand[3] == 0x58 and \
                cand[4] == len(payload) - 2 and cand[5] == PROTO_ID:
            plain = cand
            r["key"] = k_idx
            break
    if plain is None:
        r["error"] = "kein bekannter Schluessel passt (Napf neu starten?)"
        return r
    r["plain"] = plain
    r["direction"] = {DIR_FROM_DEVICE: "device->hub", DIR_FROM_HUB: "hub->device"}.get(plain[2], f"?{plain[2]:02x}")
    r["len_ok"] = plain[4] == len(payload) - 2
    r["proto_ok"] = plain[5] == PROTO_ID
    r["parity_ok"] = parity_ok(plain)
    body = plain[6:-1]
    r["messages"] = parse_body(body, multi=(plain[2] == DIR_FROM_DEVICE))
    return r


# ---------------------------------------------------------------- message layer
def device_ts(raw4: bytes) -> str:
    t = int.from_bytes(raw4, "little")
    return (f"20{t >> 26:02}-{t >> 22 & 0xF:02}-{t >> 17 & 0x1F:02} "
            f"{t >> 12 & 0x1F:02}:{t >> 6 & 0x3F:02}:{t & 0x3F:02}")


def encode_ts(when: _dt.datetime | None = None) -> bytes:
    w = (when or _dt.datetime.now(_dt.timezone.utc)).astimezone(_dt.timezone.utc)
    t = ((w.year - 2000) << 26) | (w.month << 22) | (w.day << 17) | (w.hour << 12) | (w.minute << 6) | w.second
    return t.to_bytes(4, "little")


def tag_to_str(tag: bytes) -> str:
    if tag == bytes(range(1, 8)):
        return "manual"
    if len(tag) == 7 and tag[6] == 0x01:              # FDX-B
        v = int.from_bytes(tag[:6], "little")
        return f"{v >> 38}.{v & 0x3FFFFFFFFF:012}" if v else "empty"
    if len(tag) == 7 and tag[6] == 0x03:              # HDX
        return tag[:5].hex()
    return tag.hex()


def _i32(b: bytes) -> int:
    return struct.unpack("<i", b.ljust(4, b"\0")[:4])[0]


def parse_body(body: bytes, multi: bool) -> list[dict]:
    """multi=True: device->hub, sequence of [len][message]. multi=False: one hub command."""
    out = []
    if multi:
        p = 0
        while p < len(body):
            ln = body[p]
            if ln == 0 or p + 1 + ln > len(body):
                out.append({"type": "Truncated", "raw": body[p:].hex(" ")})
                break
            out.append(parse_message(body[p + 1:p + 1 + ln]))
            p += 1 + ln
    else:
        out.append(parse_message(body))
    return out


def parse_message(v: bytes) -> dict:
    """v = [type][00][counter LE16][timestamp 4][data...] (PetHubLocal parse_frame layout)."""
    if len(v) < 8:
        return {"type": "Short", "raw": v.hex(" ")}
    m = {"type": MSG_TYPES.get(v[0], f"0x{v[0]:02x}"), "msg": v[0],
         "counter": int.from_bytes(v[2:4], "little"), "ts": device_ts(v[4:8])}
    d = v[8:]
    t = v[0]
    if t == 0x00 and d:
        m["acks"] = MSG_TYPES.get(d[0], f"0x{d[0]:02x}")
    elif t == 0x01 and d:
        m["get"] = MSG_TYPES.get(d[0], f"0x{d[0]:02x}")
    elif t == 0x09 and len(d) >= 5:
        sub, val = d[0], _i32(d[1:5])
        m["sub"] = CONFIG_SUBTYPES.get(sub, f"0x{sub:02x}")
        if sub in (0x0A, 0x0B, 0x17, 0x18):
            m["grams"] = val / 100
        else:
            m["value"] = val
    elif t == 0x0C and len(d) >= 4:
        m["battery_v"] = _i32(d[0:4]) / 1000
    elif t == 0x0D and len(v) == 20:
        m["zero"] = {1: "left", 2: "right", 3: "both"}.get(v[19], v[19])
    elif t == 0x18 and len(d) >= 27:
        m["tag"] = tag_to_str(d[0:7])
        m["action"] = FEEDER_ACTIONS.get(d[7], d[7])
        m["open_s"] = int.from_bytes(d[8:10], "little")
        m["bowls"] = d[10]
        m["left_g"] = (_i32(d[11:15]) / 100, _i32(d[15:19]) / 100)
        m["right_g"] = (_i32(d[19:23]) / 100, _i32(d[23:27]) / 100)
    if "raw" not in m and t not in (0x00, 0x18):
        m["data"] = d.hex(" ")
    return m


# ---------------------------------------------------------------- hub commands (body only)
def cmd(msg_type: int, counter: int, data: bytes, when: _dt.datetime | None = None) -> bytes:
    return bytes([msg_type, 0x00]) + (counter & 0xFFFF).to_bytes(2, "little") + encode_ts(when) + data


def cmd_ack(counter: int, acked_type: int, when=None) -> bytes:
    return cmd(0x00, counter, bytes([acked_type, 0, 0]), when)


def cmd_get(counter: int, what: int, when=None) -> bytes:
    extra = b"\xff" if what in (0x09, 0x11) else b"\x00" if what == 0x17 else b""
    return cmd(0x01, counter, bytes([what]) + extra, when)


def cmd_target(counter: int, grams: float, bowl: str = "left", when=None) -> bytes:
    sub = 0x0A if bowl == "left" else 0x0B
    return cmd(0x09, counter, bytes([sub]) + struct.pack("<i", round(grams * 100)), when)


def cmd_bowl_count(counter: int, bowls: int, when=None) -> bytes:
    return cmd(0x09, counter, bytes([0x0C]) + struct.pack("<i", bowls), when)


def cmd_close_delay(counter: int, speed: str, when=None) -> bytes:
    return cmd(0x09, counter, bytes([0x0D]) + struct.pack("<i", CLOSE_DELAY[speed]), when)


def cmd_zero(counter: int, which: str = "both", when=None) -> bytes:
    s = {"left": 1, "right": 2, "both": 3}[which]
    return cmd(0x0D, counter, bytes.fromhex("00 19 00 00 00 03 00 00 00 00 01") + bytes([s]), when)


def cmd_custom_mode(counter: int, flags: int, when=None) -> bytes:
    return cmd(0x09, counter, bytes([0x14]) + struct.pack("<i", flags), when)


# ---------------------------------------------------------------- pretty print
def fmt_message(m: dict) -> str:
    keys = [k for k in m if k not in ("type", "msg")]
    return m["type"] + " " + " ".join(f"{k}={m[k]}" for k in keys)
