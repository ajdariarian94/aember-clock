#!/usr/bin/env python3
"""A tiny QMP client for tools/qemu-demo.sh --check (standard library only).

  qmp.py SOCKET screendump FILE.png
  qmp.py SOCKET click X Y            X, Y: 0..1 of the screen (usb-tablet)
"""

from __future__ import annotations

import json
import socket
import sys
import time


def command(sock: socket.socket, f, name: str, args: dict | None = None) -> dict:
    msg = {"execute": name}
    if args:
        msg["arguments"] = args
    sock.sendall(json.dumps(msg).encode() + b"\n")
    while True:
        reply = json.loads(f.readline())
        if "return" in reply or "error" in reply:
            if "error" in reply:
                raise RuntimeError(f"{name}: {reply['error']}")
            return reply


def main(argv: list[str]) -> int:
    path, op, *rest = argv
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.connect(path)
    f = sock.makefile("r")
    json.loads(f.readline())  # greeting
    command(sock, f, "qmp_capabilities")
    if op == "screendump":
        command(sock, f, "screendump", {"filename": rest[0], "format": "png"})
    elif op == "click":
        x, y = (int(float(v) * 0x7FFF) for v in rest[:2])
        move = [
            {"type": "abs", "data": {"axis": "x", "value": x}},
            {"type": "abs", "data": {"axis": "y", "value": y}},
        ]
        command(sock, f, "input-send-event", {"events": move})
        for down in (True, False):
            time.sleep(0.1)
            command(
                sock,
                f,
                "input-send-event",
                {"events": [{"type": "btn", "data": {"down": down, "button": "left"}}]},
            )
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
