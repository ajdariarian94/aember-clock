#!/usr/bin/env python3
"""The repository's `aember` CLI: the shared one from the aember-build-helper
submodule (sdk, build, pack, install, test, mutate, all), told what this
repository is, plus two of its own:

  aember demo [--check] [-a ARCH]   the clock in aember on QEMU (tools/qemu_demo.py)
  aember cad                        the case: STL + GLB from cad/aember-clock.scad

The dev container links it as `aember` (tools/dev-init.sh)."""

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Share the SDKs aember already fetched (the sibling checkout, mounted by the
# dev container) instead of downloading ~4 GB per SDK again.
_AEMBER_SDKS = ROOT.parent / "aember" / "build" / "aember-resources"
if _AEMBER_SDKS.is_dir():
    os.environ.setdefault("AEMBER_RESOURCES_DIR", str(_AEMBER_SDKS))
sys.path.insert(0, str(ROOT / "tools" / "aember-build-helper" / "project-cli"))
from aember_project import Project, main  # noqa: E402

NAME = "aember-clock"
# aember-resources release with the SDKs (Qt since v0.1.13).
RESOURCES_VERSION = "0.1.18"
TESTS = "sdk"  # built with the x64 SDK, run through its loader: needs its libraries

# This repository's own commands: name → the program it runs.
EXTRA = {
    "cad": [sys.executable, str(ROOT / "cad" / "build.py")],
}

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] in EXTRA:
        sys.exit(subprocess.call(EXTRA[sys.argv[1]] + sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] in ("-h", "--help"):
        print(__doc__)
    project = Project(NAME, RESOURCES_VERSION, tests=TESTS, root=ROOT)
    if len(sys.argv) > 1 and sys.argv[1] == "demo":
        sys.path.insert(0, str(ROOT / "tools"))
        import qemu_demo

        sys.exit(qemu_demo.main(project, sys.argv[2:]))
    sys.exit(main(project))
