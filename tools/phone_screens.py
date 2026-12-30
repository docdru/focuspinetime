#!/usr/bin/env python3
"""Smoke test of the phone app on an emulated phone: phone_screens.py APK OUTPUT_DIRECTORY

Fails when an expected text is missing or the app crashes. Needs adb and a running emulator.
"""
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path

PACKAGE = "app.focuspinetime"


def adb(*args: str) -> bytes:
    return subprocess.run(["adb", *args], check=True, stdout=subprocess.PIPE, timeout=120).stdout


def find(text: str, timeout: float = 30) -> tuple[int, int]:
    """Waits until something on the screen has this text, description or id. Returns its middle."""
    end = time.time() + timeout
    seen: list[str] = []
    while time.time() < end:
        dump = adb("exec-out", "uiautomator", "dump", "/dev/tty").decode(errors="replace")
        match = re.search(r"<hierarchy.*</hierarchy>", dump, re.S)
        nodes = list(ET.fromstring(match[0]).iter("node")) if match else []
        seen = [node.get("text") or "" for node in nodes if node.get("text")]
        for node in nodes:
            if text in (node.get("text"), node.get("content-desc"), node.get("resource-id")):
                x1, y1, x2, y2 = map(int, re.findall(r"\d+", node.get("bounds")))
                return (x1 + x2) // 2, (y1 + y2) // 2
        time.sleep(1)
    raise SystemExit(f"'{text}' is not on the screen, but {seen}")


def tap(text: str) -> None:
    x, y = find(text)
    adb("shell", "input", "tap", str(x), str(y))
    time.sleep(1)


def main() -> None:
    apk, out = sys.argv[1], Path(sys.argv[2])
    out.mkdir(exist_ok=True)

    def shot(name: str) -> None:
        (out / f"{name}.png").write_bytes(adb("exec-out", "screencap", "-p"))

    adb("install", "-r", apk)
    adb("logcat", "-c")
    adb("shell", "am", "start", "-W", "-n", f"{PACKAGE}/.MainActivity")
    try:
        find("Connect watch")
        shot("start")
        tap("Address of the admin page")
        adb("shell", "input", "text", "http://morning.example.org")
        tap("Six-digit code")
        adb("shell", "input", "text", "123456")
        adb("shell", "input", "keyevent", "KEYCODE_BACK")  # the keyboard
        tap("Connect")
        find("This is not a valid address. It has to start with https.")
        shot("address")
        # Without the permission it says what to do
        tap("Connect watch")
        deny = find("com.android.permissioncontroller:id/permission_deny_button")
        shot("permission")
        adb("shell", "input", "tap", str(deny[0]), str(deny[1]))
    finally:
        shot("last")
        (out / "crashes.txt").write_bytes(adb("logcat", "-d", "-b", "crash"))
    if PACKAGE in (out / "crashes.txt").read_text(errors="replace"):
        raise SystemExit("The app crashed, see crashes.txt")


main()
