#!/usr/bin/env python3
"""Self-test of surepet.py against every real frame we have. Run: python3 tools/test_surepet.py"""
import datetime as dt
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surepet as sp  # noqa: E402

# Encrypted radio DATA payloads captured from a real hub + feeder
# (mretallack/catfeeder docs/Protocol.md, 2021-02-22, and the PetHubLocal zigsniff README)
HUB_TO_FEEDER = [
    "01af2d588e6c5a71178e08d66aa858afce78",
    "01b02d588e6c5a71148e08d66aa858afce7b",
    "01b62d588e6c5a71158e7bd66aa856afce07",
    "01ba2d588e6c5a710a8e7ed66aa858afce13",
    "01bb2d588e6c5a710b8e7ed66aa858afce12",
    "01c02d588e6c5a71088e64d66aa856afce05",
]
FEEDER_TO_HUB = [
    "01bf2a58b56c4867ba3b2bf7e9511aafcfc18e242186900198903da0a383c8934d00d5ddaedc0c449f01fa4716",
    "01c52a58b16c7369ba392be8e9511aaecc9de606c5af9ae49880b759f264c7bde054d5dd4ab02ba61a01fa475ded124884",
    "01c92a58b56c4867ba262be1e9511aafcf567724214cb6e498903da0bc83de934d00d5dd01260c449901fa4720",
    "01cf2a58b16c7369ba242be1e9511aaecc9de606c5af9bed9880b759f2644a441fabd5dd4ab02ba61a01fb475ded1248ed",
    "01972a58b16c7369ba13337714fc4e1e2cc0e7832aa99fda9880f1a10d9bb8bce05427cf4ab0c5b71a01e94756ed1248b1",
]

fails = 0


def check(name, cond, detail=""):
    global fails
    print(("  ok   " if cond else "  FAIL ") + name + (f"  ({detail})" if detail and not cond else ""))
    if not cond:
        fails += 1


print("1. Parity rule on all captured DATA frames")
for h in HUB_TO_FEEDER + FEEDER_TO_HUB:
    p = sp.crypt(bytes.fromhex(h))
    check(f"{len(p)} B seq {p[1]:02x}: parity, proto 7e, byte4 = len-2",
          sp.parity_ok(p) and p[5] == sp.PROTO_ID and p[4] == len(p) - 2)

print("2. Re-encode the original hub's frames byte-for-byte from decoded fields")
for h in HUB_TO_FEEDER:
    raw = bytes.fromhex(h)
    r = sp.decode_radio(raw)
    m = r["messages"][0]
    plain = r["plain"]
    # rebuild from semantics: ack of message type, counter and timestamp
    acked = {v: k for k, v in sp.MSG_TYPES.items()}[m["acks"]]
    body = bytes([0x00, 0x00]) + m["counter"].to_bytes(2, "little") + plain[10:14] + bytes([acked, 0, 0])
    again = sp.build_data(raw[1], body)
    check(f"ack {m['acks']} counter {m['counter']:#06x} ts {m['ts']}", again == raw, f"{again.hex()} != {h}")

print("3. Decode feeder events (catfeeder capture)")
r = sp.decode_radio(bytes.fromhex(FEEDER_TO_HUB[1]))
m = r["messages"][0]
check("type Feed", m["type"] == "Feed")
check("manual open", m["action"] == "Manual_Open" and m["tag"] == "manual", sp.fmt_message(m))
check("2 bowls, left start -16.36 g", m["bowls"] == 2 and m["left_g"][0] == -16.36, sp.fmt_message(m))
check("timestamp 2021-02-22", m["ts"].startswith("2021-02-22 18:5"), m["ts"])
r = sp.decode_radio(bytes.fromhex(FEEDER_TO_HUB[3]))
m = r["messages"][0]
check("manual close after 9 s", m["action"] == "Manual_Closed" and m["open_s"] == 9, sp.fmt_message(m))
r = sp.decode_radio(bytes.fromhex(FEEDER_TO_HUB[0]))
check("45 B frame = two Status16 messages", [x["type"] for x in r["messages"]] == ["Status16", "Status16"])
hub_counters = [sp.decode_radio(bytes.fromhex(h))["messages"][0]["counter"] for h in HUB_TO_FEEDER[:2]]
feeder_counters = [x["counter"] for x in r["messages"]]
check("hub ACKs carry the feeder's message counters", hub_counters == feeder_counters,
      f"{hub_counters} vs {feeder_counters}")

print("4. PetHubLocal test vectors (cloud-level messages, same body format)")
def body(s): return bytes.fromhex(s.split(" 126 ", 1)[1])
ms = sp.parse_body(body("x 126 18 0c 00 05 00 b8 c8 42 54 ae 17 00 00 d3 0c 00 00 25 01 00 00 0e 00 42 00"), True)
check("battery 6.062 V", ms[0]["battery_v"] == 6.062, str(ms))
ms = sp.parse_body(body("x 126 29 18 00 ca 00 b8 c8 42 54 14 cd 5b 07 00 e1 01 01 0b 00 02 79 fb ff ff 8c fb ff ff "
                        "d0 00 00 00 d1 00 00 00 07 00 25 01 00 00"), True)
m = ms[0]
check("animal closed, 11 s, tag 900.000123456788",
      m["action"] == "Animal_Closed" and m["open_s"] == 11 and m["tag"] == "900.000123456788", sp.fmt_message(m))
check("left -11.59 -> -11.40, right 2.08 -> 2.09",
      m["left_g"] == (-11.59, -11.4) and m["right_g"] == (2.08, 2.09), sp.fmt_message(m))

print("5. Command bodies match PetHubLocal templates / feeder docs")
t = dt.datetime(2022, 5, 1, 12, 50, 30, tzinfo=dt.timezone.utc)
check("timestamp encoding (doc example 9e cc 42 59)", sp.encode_ts(t) == bytes.fromhex("9ecc4259"))
check("target 50 g -> 09 .. 0a 88 13 00 00", sp.cmd_target(1, 50, "left", t).hex(" ") ==
      "09 00 01 00 9e cc 42 59 0a 88 13 00 00")
check("zero both -> 0d .. 00 19 00 00 00 03 00 00 00 00 01 03", sp.cmd_zero(0x26, "both", t).hex(" ") ==
      "0d 00 26 00 9e cc 42 59 00 19 00 00 00 03 00 00 00 00 01 03")
check("close delay normal -> 0d a0 0f 00 00", sp.cmd_close_delay(5, "normal", t)[8:].hex(" ") == "0d a0 0f 00 00")
check("parsing own target command", sp.parse_message(sp.cmd_target(1, 50, "left", t))["grams"] == 50.0)

print()
print("ALL OK" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
