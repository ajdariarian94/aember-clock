#!/bin/bash
# The clock in aember on QEMU: build and pack the container, put it into an
# aember checkout's image in place of aember-monitor (they would share the
# screen), boot it. Click the window like a touch screen.
#
#   tools/qemu-demo.sh [--check] [-a ARCH] [/aember_ws/aember]
#
# ARCH: x64-poky-linux (default) or aarch64-poky-linux (and their -musl);
# those QEMU windows have a USB tablet (aember's launch profiles), so clicks
# land where the mouse is.
#
# --check: headless; waits for the clock, takes a screenshot, clicks
# "Alarm" through QMP and takes another (build/qemu/*.png); fails unless
# the container runs and the click changed the screen.
#
# Run in the dev container (aember's image: SDK, QEMU, the aember CLI).
# aember's overlay is restored right after `aember app pack`; its packed
# image keeps the clock until the next `aember app pack` there.
set -euo pipefail

CHECK=0
ARCH=x64-poky-linux
AEMBER=/aember_ws/aember
while [ $# -gt 0 ]; do
  case "$1" in
    --check) CHECK=1 ;;
    -a | --arch) ARCH="$2"; shift ;;
    -h | --help) sed -n '2,17p' "$0"; exit 0 ;;
    -*) echo "unknown option $1 (see --help)" >&2; exit 2 ;;
    *) AEMBER="$1" ;;
  esac
  shift
done
case "$ARCH" in
  x64-poky-linux | x64-poky-linux-musl | aarch64-poky-linux | aarch64-poky-linux-musl) ;;
  *) echo "$ARCH: no clickable QEMU window yet (x64 and aarch64 only)" >&2; exit 2 ;;
esac
CLOCK="$(cd "$(dirname "$0")/.." && pwd)"
OVERLAY="$AEMBER/resources/$ARCH/rootfs"
WORK="$CLOCK/build/qemu"
export PATH=/venv/bin:$PATH:/usr/sbin
export AEMBER_RESOURCES_DIR="${AEMBER_RESOURCES_DIR:-$AEMBER/build/aember-resources}"
# aember's own CLI, through its launcher (`aember` here is this repo's CLI).
# aember app pack runs guestfish in a sibling container: HOST_ROOT_PATH must
# be the aember checkout's path on the Docker host (the dev container sets it).
AE=(/venv/bin/python "$AEMBER/aember-cli/run.py")

[ -d "$OVERLAY/etc/aember" ] || {
  echo "no aember checkout at $AEMBER (overlay $OVERLAY missing)" >&2
  exit 2
}
if ! docker info >/dev/null 2>&1; then
  # A terminal opened before dev-init.sh added the docker group.
  sudo -n setfacl -m "u:$(id -un):rw" /var/run/docker.sock 2>/dev/null || true
  docker info >/dev/null 2>&1 || {
    echo "no access to /var/run/docker.sock (aember app pack needs docker)" >&2
    exit 2
  }
fi
[ -n "${HOST_ROOT_PATH:-}" ] || {
  echo "HOST_ROOT_PATH is not set (the aember checkout's path on the Docker host)" >&2
  exit 2
}
rm -rf "$WORK" && mkdir -p "$WORK"
cp "$OVERLAY/etc/aember/containers.json" "$WORK/containers.json.orig"
restore() {
  cp "$WORK/containers.json.orig" "$OVERLAY/etc/aember/containers.json"
  rm -f "$OVERLAY/var/lib/aember/packages/aember-clock.aember"
}
trap restore EXIT

echo "demo: 1/3 build and pack aember-clock ($ARCH)"
"$CLOCK/aember-cli/run.py" build -a $ARCH >"$WORK/build.log" 2>&1 || { tail -30 "$WORK/build.log"; exit 1; }
"$CLOCK/aember-cli/run.py" pack -a $ARCH >>"$WORK/build.log" 2>&1 || { tail -30 "$WORK/build.log"; exit 1; }

echo "demo: 2/3 into aember's image (instead of aember-monitor), aember app pack"
"$CLOCK/aember-cli/run.py" install -a $ARCH "$AEMBER" >>"$WORK/build.log" 2>&1
python3 - "$OVERLAY/etc/aember/containers.json" <<'PY'
import json, sys
path = sys.argv[1]
c = json.load(open(path))
c["containers"] = [e for e in c["containers"] if e["name"] != "aember-monitor"]
json.dump(c, open(path, "w"), indent=2)
PY
(cd "$AEMBER" && "${AE[@]}" app pack --architecture "$ARCH" >"$WORK/pack.log" 2>&1) || { tail -30 "$WORK/pack.log"; exit 1; }
restore
trap - EXIT

if [ $CHECK = 0 ]; then
  echo "demo: 3/3 QEMU window: the clock comes up ~15 s after boot; click it"
  cd "$AEMBER" && exec "${AE[@]}" app launch --architecture "$ARCH"
fi

echo "demo: 3/3 QEMU headless, screenshot, click, screenshot"
QMP="$WORK/qmp.sock"
LOG="$WORK/boot.log"
(cd "$AEMBER" && timeout 300 "${AE[@]}" app launch --architecture "$ARCH" --headless --timeout 270 --qmp "$QMP") >"$LOG" 2>&1 &
QEMU=$!
for _ in $(seq 240); do
  sleep 1
  grep -a -q "Container 'aember-clock': starting -> running" "$LOG" && break
done
sleep 12  # Qt starts, the first frame, the weather
python3 "$CLOCK/tools/qmp.py" "$QMP" screendump "$WORK/clock.png"
# "Alarm" is the bottom-left button (ui.cpp ClockButtons): 25 % across, 90 % down.
python3 "$CLOCK/tools/qmp.py" "$QMP" click 0.25 0.9
sleep 2
python3 "$CLOCK/tools/qmp.py" "$QMP" screendump "$WORK/alarm.png"
kill $QEMU 2>/dev/null || true
wait $QEMU 2>/dev/null || true
CLEAN="$WORK/boot.clean.log"
sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' "$LOG" | tr -d '\r' >"$CLEAN"

fail=0
check() { if grep -a -q -- "$1" "$CLEAN"; then echo "  ok   $2"; else echo "  FAIL $2"; fail=1; fi; }
check "Container 'aember-clock': starting -> running" "aember-clock running"
if cmp -s "$WORK/clock.png" "$WORK/alarm.png"; then
  echo "  FAIL the click did not change the screen"; fail=1
else
  echo "  ok   the click changed the screen ($WORK/clock.png → alarm.png)"
fi
echo "demo: boot log $LOG"
exit $fail
