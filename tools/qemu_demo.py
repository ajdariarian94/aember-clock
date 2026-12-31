#!/usr/bin/env python3
"""`aember demo`: the clock in a released aember, on QEMU. Click the window
like a touch screen.

  aember demo [-a ARCH]           a window
  aember demo --check [-a ARCH]   headless: waits for the clock, takes a
                                  screenshot, clicks "Alarm" and takes
                                  another (build/qemu/*.png); fails unless
                                  the clock runs and the click changed the
                                  screen

The clock is this repository's build; the OS is a downloaded aember release
(aember-build-helper's `aember qemu`), never built here. The clock is its
only container: aember-monitor would draw on the same screen."""

from __future__ import annotations

import argparse
import json
import logging
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "aember-build-helper" / "project-cli"))
from aember_project import Project, build, qemu, sdk  # noqa: E402

# QEMU windows with a USB tablet: a click lands where the mouse is.
ARCHS = [a for a in sdk.ARCHS if a.startswith(("x64-", "aarch64-"))]
WORK = ROOT / "build" / "qemu"


def qmp(sock: Path, *args: str) -> None:
    cmd = [sys.executable, str(ROOT / "tools" / "qmp.py"), str(sock), *args]
    subprocess.run(cmd, check=True)


def check(project: Project, spec: dict, cmd: list[str]) -> bool:
    sock, log = WORK / "qmp.sock", WORK / "boot.log"
    before, after = WORK / "clock.png", WORK / "alarm.png"
    for f in (sock, before, after):
        f.unlink(missing_ok=True)
    proc = subprocess.Popen(
        [*cmd, "-qmp", f"unix:{sock},server=on,wait=off"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        errors="replace",
    )
    try:
        wanted = spec["container_running"].replace("{name}", project.name)
        if not qemu.wait_for_line(proc, wanted, 240, log):
            print(f"FAIL the clock didn't start, see {log}")
            return False
        time.sleep(12)  # Qt starts, the first frame, the weather
        qmp(sock, "screendump", str(before))
        # "Alarm" is the bottom-left button (ui.cpp ClockButtons).
        qmp(sock, "click", "0.25", "0.9")
        time.sleep(2)
        qmp(sock, "screendump", str(after))
    finally:
        proc.kill()
        proc.wait()
    if before.read_bytes() == after.read_bytes():
        print("FAIL the click did not change the screen")
        return False
    print(f"ok   the clock runs, the click changed the screen ({before}, {after})")
    return True


def main(project: Project, argv: list[str]) -> int:
    ap = argparse.ArgumentParser(
        prog="aember demo",
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("-a", "--arch", default="x64-poky-linux", choices=ARCHS)
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args(argv)
    logging.basicConfig(level=logging.INFO, format="%(name)s: %(message)s")

    sdk.fetch(project, args.arch)
    build.cross_build(project, args.arch)
    packed = build.pack(project, args.arch)

    WORK.mkdir(parents=True, exist_ok=True)
    board = WORK / "clock-only.json"
    entry = json.loads((packed / "container.json").read_text())
    board.write_text(json.dumps({"allow_unsigned": True, "containers": [entry]}))
    image = qemu.fetch_image(project, args.arch, project.aember_version)
    spec = qemu.load_qemu_json(image)
    disk = qemu.prepare(
        project,
        args.arch,
        image,
        WORK / args.arch,
        files=[(board, qemu.CONTAINERS_JSON)],
    )
    cmd = qemu.command(spec["headless" if args.check else "window"], image, disk)
    if args.check:
        return 0 if check(project, spec, cmd) else 1
    print("The clock appears about 15 s after boot; close the window to stop.")
    return subprocess.call(cmd)
