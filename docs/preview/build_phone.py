#!/usr/bin/env python3
"""Writes phone.html from phone.src.html with the app's own texts and pictures. Run it after changing them."""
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
page = (HERE / "phone.src.html").read_text()
page = page.replace("@FONT@", base64.b64encode(font).decode())
page = page.replace("@TEXT@", embed({"en": texts("values"), "de": texts("values-de")}))
page = page.replace("@ICONS@", embed([{k: i[k] for k in ("id", "key", "en", "de", "ui") if k in i} for i in icons]))
(HERE / "phone.html").write_text(page)
