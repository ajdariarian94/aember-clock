#!/usr/bin/env bash
# The clock in a fleet, all on this machine: an aember-fleet server in Docker
# (localhost:8443) and the clock in QEMU (a released aember image with
# aember-auth, the fleet agent and this clock; the server built into
# auth.json, no join token). The clock shows its claim code under
# Settings -> Fleet; claim it, then push it a newer clock.
#
#   tools/fleet-demo.sh up [--headless]  server + build + boot (window)
#   tools/fleet-demo.sh admin ARGS...    aember-fleet in the server container:
#                                          admin login       (admin / admin)
#                                          admin passwd      (required next)
#                                          admin devices
#                                          admin claim K7QF-29XM --group home
#   tools/fleet-demo.sh push VERSION     build the clock as VERSION, upload it
#                                        to the fleet, assign it to group home
#   tools/fleet-demo.sh down             stop the server (its data stays)
#   tools/fleet-demo.sh reset            stop it and forget its data
#
# Run in the dev container (docker, the SDKs, QEMU); the sibling checkouts
# ../aember-auth and ../aember-fleet are built from source.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ws="$(cd "$here/.." && pwd)"
arch=x64-poky-linux
name=aember-fleet-demo
port=8443
group=home
work="$here/build/fleet-demo"
# Share the SDKs aember already installed (one download instead of three).
if [ -z "${AEMBER_RESOURCES_DIR:-}" ] && [ -d "$ws/aember/build/aember-resources" ]; then
  export AEMBER_RESOURCES_DIR="$ws/aember/build/aember-resources"
fi

say() { printf '\033[1mfleet-demo:\033[0m %s\n' "$*"; }

running() { [ -n "$(docker ps -q -f "name=^${name}$")" ]; }

# Admin commands as a script (the server's admin token, no login).
script_admin() {
  docker exec "$name" aember-fleet --data /data \
    --server "https://127.0.0.1:$port" "$@"
}

server_up() {
  say "fleet server image (../aember-fleet/server)"
  docker build -q -t aember-fleet "$ws/aember-fleet/server" >/dev/null
  if ! running; then
    say "starting the fleet server on https://localhost:$port"
    # The data (CA, certificate, users, devices) and the demo's own fleet
    # release key live in Docker volumes: kept across `down`/`up`.
    docker run -d --rm --name "$name" --network host \
      -v aember-fleet-demo-data:/data -v aember-fleet-demo-keys:/keys \
      --entrypoint sh aember-fleet -c "
        test -f /data/tls/ca.crt || aember-fleet --data /data init \
          --name localhost --ip 127.0.0.1 --ip 10.0.2.2 \
          --release-key /keys/release.key >/dev/null
        exec aember-fleet --data /data serve --port $port" >/dev/null
  fi
  for _ in $(seq 60); do
    script_admin devices >/dev/null 2>&1 && return 0
    sleep 1
  done
  docker logs --tail 30 "$name" >&2
  echo "fleet server didn't come up" >&2
  exit 1
}

configs() {
  mkdir -p "$work"
  docker exec "$name" cat /data/tls/ca.crt >"$work/ca.pem"
  # QEMU reaches this machine at 10.0.2.2; the certificate is for localhost.
  cat >"$work/auth.json" <<EOF
{
  "server": "https://localhost:$port",
  "connect": "10.0.2.2",
  "ca": "/etc/aember-auth/ca.pem",
  "name": "aember-clock"
}
EOF
  cat >"$work/fleet.json" <<EOF
{
  "release_public_key": "$(docker exec "$name" cat /data/release.pub | tr -d '\n')",
  "arch": "$arch",
  "health_seconds": 20
}
EOF
}

# The board's containers: the fleet's two and the clock. The released image
# also starts aember-monitor, which would draw over the clock (one screen).
board() {
  python3 - "$work/containers.json" "$@" <<'EOF'
import json, sys
out, *bundles = sys.argv[1:]
containers = [json.load(open(f"{b}/container.json")) for b in bundles]
with open(out, "w") as f:
    json.dump({"allow_unsigned": True, "containers": containers}, f, indent=2)
EOF
}

# The clock's version is read when CMake configures: configure afresh.
fresh_clock_config() { rm -f "$here/build/configure/$arch/Release/CMakeCache.txt"; }

pack() {  # pack <repo dir>
  say "building $(basename "$1") for $arch"
  (cd "$1" && { [ -d tools/aember-build-helper/project-cli ] || git submodule update -q --init; } \
    && python3 aember-cli/run.py all -a "$arch")
}

up() {
  server_up
  configs
  pack "$ws/aember-auth"
  pack "$ws/aember-fleet"
  fresh_clock_config
  pack "$here"
  local auth="$ws/aember-auth/build/aember-out/$arch/aember-auth"
  local agent="$ws/aember-fleet/build/aember-out/$arch/aember-fleet-agent"
  board "$auth" "$agent" "$here/build/aember-out/$arch/aember-clock"
  local mode=()
  [ "${1:-}" = --headless ] && mode=(--headless)
  say "booting the clock; Settings -> Fleet shows its claim code. Then:"
  say "  https://localhost:$port in a browser, or $0 admin login  (admin / admin,"
  say "    then choose a new password: the page asks, or $0 admin passwd)"
  say "  $0 admin claim <code> --group $group"
  say "  $0 push 0.2.0"
  python3 "$here/aember-cli/run.py" qemu "${mode[@]}" \
    --with "$auth" \
    --with "$agent" \
    --file "$work/containers.json:/etc/aember/containers.json" \
    --file "$work/auth.json:/etc/aember/auth/auth.json" \
    --file "$work/ca.pem:/etc/aember/auth/ca.pem" \
    --file "$work/fleet.json:/etc/aember/fleet/fleet.json"
}

push() {
  local version="${1:?push VERSION}"
  running || { echo "the fleet server isn't running: $0 up" >&2; exit 1; }
  say "building aember-clock $version"
  fresh_clock_config
  (cd "$here" && AEMBER_CLOCK_VERSION="$version" python3 aember-cli/run.py build -a "$arch" \
    && python3 aember-cli/run.py pack -a "$arch")
  local package="$here/build/aember-out/$arch/aember-clock/aember-clock.aember"
  docker cp "$package" "$name:/tmp/aember-clock-$version.aember" >/dev/null
  say "uploading it (signed with the demo's fleet release key) and assigning it to $group"
  script_admin upload "/tmp/aember-clock-$version.aember" --container aember-clock \
    --version "$version" --arch "$arch" --release-key /keys/release.key >/dev/null
  script_admin assign aember-clock "$version" --group "$group"
  say "the clock installs it within a minute (Settings -> Fleet shows the version)"
}

case "${1:-up}" in
  up) shift || true; up "$@" ;;
  admin) shift; docker exec -it "$name" aember-fleet --server "https://127.0.0.1:$port" \
           --ca /data/tls/ca.crt "$@" ;;
  push) shift; push "$@" ;;
  down) docker rm -f "$name" >/dev/null 2>&1 || true; say "stopped" ;;
  reset)
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker volume rm aember-fleet-demo-data aember-fleet-demo-keys >/dev/null 2>&1 || true
    say "server stopped, its data forgotten" ;;
  *) sed -n '2,20p' "$0"; exit 2 ;;
esac
