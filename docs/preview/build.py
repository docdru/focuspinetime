#!/usr/bin/env python3
"""Writes the two previews from their .src.html files, the watch screens in face.js, and the app's own texts and
pictures. Run it after changing any of them."""
import base64
import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def texts(folder: str) -> dict[str, str]:
    tree = ET.parse(ROOT / f"companion/app/src/main/res/{folder}/strings.xml")
    return {s.get("name"): re.sub(r"\\(.)", r"\1", s.text) for s in tree.iter("string")}


def embed(value: object) -> str:
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")


icons = json.loads((ROOT / "protocol/icons.json").read_text())["icons"]
font = (ROOT / "firmware/src/displayapp/fonts/kids-icons/kids-icons.ttf").read_bytes()
parts = {
    "@FONT@": base64.b64encode(font).decode(),
    "@FACE@": (HERE / "face.js").read_text(),
    "@TEXT@": embed({"en": texts("values"), "de": texts("values-de")}),
    "@ICONS@": embed([{k: i[k] for k in ("id", "key", "en", "de", "ui", "treat") if k in i} for i in icons]),
}
for name in ("watch", "phone"):
    page = (HERE / f"{name}.src.html").read_text()
    for mark, text in parts.items():
        page = page.replace(mark, text)
    (HERE / f"{name}.html").write_text(page)
