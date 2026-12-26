#!/bin/bash
# Dev container start: the submodule, and access to the host's Docker socket
# (aember app pack needs docker; the socket's group differs per host).
set -u
git -C /aember_ws/aember-clock submodule update --init
if [ -S /var/run/docker.sock ] && ! docker info >/dev/null 2>&1; then
  gid=$(stat -c %g /var/run/docker.sock)
  name=$(getent group "$gid" | cut -d: -f1)
  if [ -z "$name" ]; then name=hostdocker; sudo groupadd -g "$gid" "$name"; fi
  sudo usermod -aG "$name" dev
  echo "dev-init: added dev to group $name (gid $gid); new terminals can use docker"
fi
