#!/usr/bin/env python3
"""Encodes a plan (protocol/PROTOCOL.md).

make_plan.py vectors               rewrite the .bin files next to protocol/vectors/*.json
make_plan.py now [minutes_ago] F   write a sample morning that began minutes_ago to file F, for the simulator
"""
import datetime
import json
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ICONS = {i["key"]: i["id"] for i in json.loads((ROOT / "protocol/icons.json").read_text())["icons"]}


def encode(plan: dict) -> bytes:
    out = struct.pack("<2sBBI", b"FP", 1, len(plan["entries"]), plan["planId"])
    for e in plan["entries"]:
        date = (datetime.date.fromisoformat(e["date"]) - datetime.date(1970, 1, 1)).days
        h, m = map(int, e["start"].split(":"))
        out += struct.pack("<HHBB", date, h * 60 + m, e.get("kind", 0), len(e["steps"]))
        for s in e["steps"]:
            out += bytes([ICONS[s["icon"]], s["color"], s["minutes"], s.get("reminders", 0)])
    return out + struct.pack("<I", zlib.crc32(out))


def main() -> None:
    if sys.argv[1] == "vectors":
        for path in sorted((ROOT / "protocol/vectors").glob("*.json")):
            path.with_suffix(".bin").write_bytes(encode(json.loads(path.read_text())))
        return
    ago = int(sys.argv[2]) if len(sys.argv) > 3 else 0
    start = datetime.datetime.now() - datetime.timedelta(minutes=ago)
    sample = json.loads((ROOT / "protocol/vectors/school-morning.json").read_text())
    entry = sample["entries"][0]
    entry["date"], entry["start"] = start.date().isoformat(), start.strftime("%H:%M")
    sample["entries"] = [entry]
    Path(sys.argv[-1]).write_bytes(encode(sample))


main()
