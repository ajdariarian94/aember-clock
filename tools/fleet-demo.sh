#!/usr/bin/env bash
# The clock in a fleet, all on this machine: an aember-fleet server in Docker
# (localhost:8443) and the clock in QEMU (a released aember image with
# aember-auth, the fleet agent and this clock; the server built into
# auth.json, no join token). The clock shows its claim code under
# Settings -> Fleet; claim it, then push it a newer clock.
#
#   tools/fleet-demo.sh up [--empty] [--headless]
#                                        server + build + boot (window).
#                                        --empty: a device without any app;
#                                        claim it, then install the clock
#                                        from the page or with push
#   tools/fleet-demo.sh server           only the fleet server
#   tools/fleet-demo.sh device [--empty] [--headless]   only the device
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
# Run it in any terminal with docker: building and QEMU then happen in a
# throwaway container of aember's dev image. In the dev container it runs as
# it is. The sibling checkouts ../aember-auth and ../aember-fleet are built
# from source. $AEMBER_IMAGE: an aember build/package/<arch>/Release instead of
# the released image; $FLEET_DEMO_PORT: a second demo next to the first.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ws="$(cd "$here/.." && pwd)"
arch=x64-poky-linux
port="${FLEET_DEMO_PORT:-8443}"
name=aember-fleet-demo
[ "$port" = 8443 ] || name="aember-fleet-demo-$port"
group=home
work="$here/build/$name"
dev_image="${AEMBER_DEV_IMAGE:-ghcr.io/ajdariarian94/aember-dev:latest}"
# Share the SDKs aember already installed (one download instead of three).
if [ -z "${AEMBER_RESOURCES_DIR:-}" ] && [ -d "$ws/aember/build/aember-resources" ]; then
  export AEMBER_RESOURCES_DIR="$ws/aember/build/aember-resources"
fi

say() { printf '\033[1mfleet-demo:\033[0m %s\n' "$*"; }

# On the host: the same command again in the dev image, as this user. The
# workspace is at /aember_ws like in the dev container (one CMake cache).
in_dev_image() {
  [ -e /.dockerenv ] && return 0
  local args=(--rm -i --init --net=host --privileged --ulimit core=0
    --user "$(id -u):$(id -g)" -e HOME=/tmp -e DISPLAY -e FLEET_DEMO_PORT
    --group-add "$(stat -c %g /var/run/docker.sock)"
    -v /var/run/docker.sock:/var/run/docker.sock
    -v "$ws:/aember_ws" -w "/aember_ws/$(basename "$here")")
  [ -t 0 ] && [ -t 1 ] && args+=(-t)
  [ -e /dev/kvm ] && args+=(--group-add "$(stat -c %g /dev/kvm)")
  [ -d /tmp/.X11-unix ] && args+=(-v /tmp/.X11-unix:/tmp/.X11-unix)
  [ -n "${AEMBER_IMAGE:-}" ] && args+=(-v "$(realpath "$AEMBER_IMAGE"):/aember-image:ro"
    -e AEMBER_IMAGE=/aember-image)
  exec docker run "${args[@]}" "$dev_image" tools/fleet-demo.sh "$@"
}

running() { [ -n "$(docker ps -q -f "name=^${name}$")" ]; }

# Admin commands as a script (the server's admin token, no login).
script_admin() {
  docker exec "$name" aember-fleet --data /data \
    --server "https://127.0.0.1:$port" "$@"
}

server_up() {
  say "fleet server image (../aember-fleet/server)"
  docker build -q -t aember-fleet "$ws/aember-fleet/server" >/dev/null
  # An older server (e.g. from before a git pull) is replaced; its data stays.
  if running && [ "$(docker inspect -f '{{.Image}}' "$name")" != \
      "$(docker image inspect -f '{{.Id}}' aember-fleet)" ]; then
    say "the running server is an older build: restarting it (its data stays)"
    docker rm -f "$name" >/dev/null
  fi
  if ! running; then
    say "starting the fleet server on https://localhost:$port"
    # The data (CA, certificate, users, devices) and the demo's own fleet
    # release key live in Docker volumes: kept across `down`/`up`.
    docker run -d --rm --name "$name" --network host \
      -v "$name-data:/data" -v "$name-keys:/keys" \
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

device() {
  local empty='' mode=() image=()
  for a in "$@"; do
    case "$a" in
      --empty) empty=1 ;;
      --headless) mode=(--headless) ;;
      *) echo "unknown option $a" >&2; exit 2 ;;
    esac
  done
  [ -n "${AEMBER_IMAGE:-}" ] && image=(--image "$AEMBER_IMAGE")
  running || { echo "the fleet server isn't running: $0 server" >&2; exit 1; }
  configs
  pack "$ws/aember-auth"
  pack "$ws/aember-fleet"
  fresh_clock_config
  pack "$here"
  local auth="$ws/aember-auth/build/aember-out/$arch/aember-auth"
  local agent="$ws/aember-fleet/build/aember-out/$arch/aember-fleet-agent"
  if [ -n "$empty" ]; then
    board "$auth" "$agent"
    say "booting an empty device. Claim it in the page's device list (group $group);"
    say "  its first app: $0 push 0.2.0. Then:"
  else
    board "$auth" "$agent" "$here/build/aember-out/$arch/aember-clock"
    say "booting the clock; Settings -> Fleet shows its claim code. Then:"
  fi
  say "  https://localhost:$port in a browser, or $0 admin login  (admin / admin,"
  say "    then choose a new password: the page asks, or $0 admin passwd)"
  say "  $0 admin claim <code> --group $group"
  say "  $0 push 0.2.0"
  python3 "$here/aember-cli/run.py" qemu "${mode[@]}" "${image[@]}" \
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
  up) shift || true; in_dev_image up "$@"; server_up; device "$@" ;;
  server) server_up; say "https://localhost:$port  (admin / admin the first time)" ;;
  device) shift; in_dev_image device "$@"; device "$@" ;;
  admin) shift; docker exec -it "$name" aember-fleet --server "https://127.0.0.1:$port" \
           --ca /data/tls/ca.crt "$@" ;;
  push) shift; in_dev_image push "$@"; push "$@" ;;
  down) docker rm -f "$name" >/dev/null 2>&1 || true; say "stopped" ;;
  reset)
    docker rm -f "$name" >/dev/null 2>&1 || true
    docker volume rm "$name-data" "$name-keys" >/dev/null 2>&1 || true
    say "server stopped, its data forgotten" ;;
  *) sed -n '2,27p' "$0"; exit 2 ;;
esac
