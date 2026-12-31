#!/usr/bin/env bash
# One release of the clock for a fleet: compile, pack and sign it. Nothing
# else is built or started. Upload the file it names on the fleet's page.
#
#   tools/release.sh VERSION [ARCH]      e.g. 0.2.0 (ARCH: x64-poky-linux)
#
# Any terminal with Docker (it then compiles in a throwaway container of
# aember's dev image), or the dev container. Keys: $AEMBER_RELEASE_KEY signs
# the release, $AEMBER_PACKAGE_KEY the package; without them, those of a local
# server (../aember-fleet: tools/dev-server.sh up).
set -euo pipefail

[ $# -ge 1 ] && [ "${1#-}" = "$1" ] || { sed -n '2,11p' "$0"; exit 2; }
version="$1"
arch="${2:-x64-poky-linux}"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ws="$(cd "$here/.." && pwd)"
cd "$here"

if [ -z "${AEMBER_RELEASE_KEY:-}" ]; then
  keys="$ws/aember-fleet/build/dev-server${FLEET_PORT:+-$FLEET_PORT}/keys.env"
  [ -f "$keys" ] || {
    echo "no key: start a local server (aember-fleet: tools/dev-server.sh up)" >&2
    echo "or set AEMBER_RELEASE_KEY and AEMBER_PACKAGE_KEY" >&2
    exit 1
  }
  # shellcheck disable=SC1090
  source "$keys"
fi

if [ ! -e /.dockerenv ]; then
  # The same again in the dev image. The workspace is at /aember_ws like in
  # the dev container (one CMake cache); the keys are mounted read-only.
  args=(--rm --init --user "$(id -u):$(id -g)" -e HOME=/tmp
    -v "$ws:/aember_ws" -w "/aember_ws/$(basename "$here")"
    -v "$(realpath "$AEMBER_RELEASE_KEY"):/keys/release.key:ro"
    -e AEMBER_RELEASE_KEY=/keys/release.key)
  if [ -n "${AEMBER_PACKAGE_KEY:-}" ]; then
    args+=(-v "$(realpath "$AEMBER_PACKAGE_KEY"):/keys/package.key:ro"
      -e AEMBER_PACKAGE_KEY=/keys/package.key)
  fi
  exec docker run "${args[@]}" \
    "${AEMBER_DEV_IMAGE:-ghcr.io/ajdariarian94/aember-dev:latest}" \
    tools/release.sh "$version" "$arch"
fi

AEMBER_CLOCK_VERSION="$version" python3 aember-cli/run.py all -a "$arch"
python3 aember-cli/run.py sign -a "$arch" --version "$version"
# The next build empties aember-out/: releases are kept apart.
mkdir -p build/releases
file="aember-clock-$version-$arch.aember-release"
mv "build/aember-out/$arch/aember-clock/$file" "build/releases/$file"
echo "Upload on the fleet's page (Rollout): build/releases/$file"
