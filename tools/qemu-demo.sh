#!/bin/bash
# The clock in aember on QEMU (x64): build and pack the container, put it
# into an aember checkout's x64 image in place of aember-monitor (they would
# share the screen), boot it. Click the window like a touch screen.
#
#   tools/qemu-demo.sh [--check] [/aember_ws/aember]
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
if [ "${1:-}" = "--check" ]; then CHECK=1; shift; fi
CLOCK="$(cd "$(dirname "$0")/.." && pwd)"
AEMBER="${1:-/aember_ws/aember}"
ARCH=x64-poky-linux
OVERLAY="$AEMBER/resources/$ARCH/rootfs"
WORK="$CLOCK/build/qemu"
export PATH=/venv/bin:$PATH:/usr/sbin
export AEMBER_RESOURCES_DIR="${AEMBER_RESOURCES_DIR:-$AEMBER/build/aember-resources}"
# aember's CLI: installed in its dev container, else through its launcher.
# aember app pack runs guestfish in a sibling container: HOST_ROOT_PATH must
# be the aember checkout's path on the Docker host (aember's dev container
# sets it).
if type -P aember >/dev/null; then AE=(aember); else AE=(/venv/bin/python "$AEMBER/aember-cli/run.py"); fi

[ -d "$OVERLAY/etc/aember" ] || { echo "no aember overlay at $OVERLAY" >&2; exit 2; }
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
(cd "$AEMBER" && "${AE[@]}" app pack >"$WORK/pack.log" 2>&1) || { tail -30 "$WORK/pack.log"; exit 1; }
restore
trap - EXIT

if [ $CHECK = 0 ]; then
  echo "demo: 3/3 QEMU window: the clock comes up ~15 s after boot; click it"
  cd "$AEMBER" && exec "${AE[@]}" app launch
fi

echo "demo: 3/3 QEMU headless, screenshot, click, screenshot"
QMP="$WORK/qmp.sock"
LOG="$WORK/boot.log"
(cd "$AEMBER" && timeout 150 "${AE[@]}" app launch --headless --timeout 120 --qmp "$QMP") >"$LOG" 2>&1 &
QEMU=$!
for _ in $(seq 90); do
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
