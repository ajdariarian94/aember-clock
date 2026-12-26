#!/usr/bin/env python3
"""The repository's `aember` CLI (sdk, build, pack, install, test, all):
the shared one from the aember-build-helper submodule, told what this
repository is. `aember-cli/run.py --help`."""

import os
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
RESOURCES_VERSION = "0.1.17"
TESTS = "sdk"  # built with the x64 SDK, run through its loader: needs its libraries

if __name__ == "__main__":
    sys.exit(main(Project(NAME, RESOURCES_VERSION, tests=TESTS, root=ROOT)))
