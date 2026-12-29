#!/usr/bin/env python3
"""Encodes a plan (protocol/PROTOCOL.md).

make_plan.py vectors               rewrite the .bin files next to protocol/vectors/*.json
make_plan.py now [minutes_ago] F [routine|checklist]
                                   write a sample morning (or the other) that began minutes_ago to file F, for the simulator
"""
import datetime
import json
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ICONS = {i["key"]: i["id"] for i in json.loads((ROOT / "protocol/icons.json").read_text())["icons"]}


def minutes(time: str) -> int:
    h, m = map(int, time.split(":"))
    return h * 60 + m


def encode(plan: dict) -> bytes:
    o = plan["options"]
    flags = int(o["reminders"] == "even")
    out = struct.pack("<2sBBI", b"FP", 3, len(plan["entries"]), plan["planId"])
    out += bytes([flags, o["sceneMinutes"], o["repeatMinutes"], o["maxRepeats"], o["lateMinutes"], o["starGoal"], ICONS[o["treat"]], 0])
    for e in plan["entries"]:
        kind = ["morning", "routine", "checklist"].index(e.get("kind", "morning"))
        date = (datetime.date.fromisoformat(e["date"]) - datetime.date(1970, 1, 1)).days
        out += struct.pack(
            "<HHHBBBB", date, minutes(e["wake"]), minutes(e["leave"]), len(e["steps"]), len(e["questions"]), kind, e.get("remindEvery", 0)
        )
        for s in e["steps"]:
            out += bytes([ICONS[s["icon"]], s["color"], s["minutes"], s.get("reminders", 0), s.get("askAfter", 0)])
        for q in e["questions"]:
            out += struct.pack("<BH", ICONS[q["icon"]], minutes(q["at"]))
    return out + struct.pack("<I", zlib.crc32(out))


def main() -> None:
    if sys.argv[1] == "vectors":
        for path in sorted((ROOT / "protocol/vectors").glob("*.json")):
            path.with_suffix(".bin").write_bytes(encode(json.loads(path.read_text())))
        return
    args = sys.argv[2:]
    kind = args.pop() if args[-1] in ("routine", "checklist") else "morning"
    ago = int(args[0]) if len(args) > 1 else 0
    wake = datetime.datetime.now() - datetime.timedelta(minutes=ago)
    name = "school-morning" if kind == "morning" else "afternoon"
    sample = json.loads((ROOT / f"protocol/vectors/{name}.json").read_text())
    entry = next(e for e in sample["entries"] if e.get("kind", "morning") == kind)
    shift = datetime.timedelta(minutes=wake.hour * 60 + wake.minute - minutes(entry["wake"]))

    def moved(time: str) -> str:
        return (datetime.datetime(2000, 1, 2) + datetime.timedelta(minutes=minutes(time)) + shift).strftime("%H:%M")

    entry["date"], entry["wake"], entry["leave"] = wake.date().isoformat(), moved(entry["wake"]), moved(entry["leave"])
    for question in entry["questions"]:
        question["at"] = moved(question["at"])
    sample["entries"] = [entry]
    Path(args[-1]).write_bytes(encode(sample))


main()
