#!/bin/bash
# Dev container start: the submodule, the `aember` command (this repo's
# CLI, like aember's dev container links its own), and access to the host's
# Docker socket (aember app pack needs docker; its group differs per host).
set -u
git -C /aember_ws/aember-clock submodule update --init
ln -sf /aember_ws/aember-clock/aember-cli/run.py /venv/bin/aember
grep -q "AEMBER-CLOCK PATH" "$HOME/.bashrc" 2>/dev/null || cat >>"$HOME/.bashrc" <<'RC'
# AEMBER-CLOCK PATH: `aember` = aember-cli/run.py
case ":$PATH:" in *:/venv/bin:*) ;; *) export PATH="/venv/bin:$PATH" ;; esac
RC
if [ -S /var/run/docker.sock ] && ! docker info >/dev/null 2>&1; then
  gid=$(stat -c %g /var/run/docker.sock)
  name=$(getent group "$gid" | cut -d: -f1)
  if [ -z "$name" ]; then name=hostdocker; sudo groupadd -g "$gid" "$name"; fi
  sudo usermod -aG "$name" dev
  # usermod only reaches new login sessions; an ACL works in open terminals
  # too (aember's init.sh does the same).
  sudo setfacl -m u:dev:rw /var/run/docker.sock 2>/dev/null || true
fi
