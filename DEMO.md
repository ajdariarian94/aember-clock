# Demo script (Embedded World)

Three acts, about ten minutes, two clocks on the table: the demo unit and a
second one (or the QEMU clock on the laptop, `aember demo`). What the
audience sees: the clocks update by themselves, a broken release fixes
itself, and pulling the plug in the middle of a system update does no harm.

## Rehearse on the laptop (no hardware)

`tools/fleet-demo.sh up` runs the whole thing on one machine: an
aember-fleet server in Docker on `localhost:8443` and the clock in QEMU
(released aember, aember-auth, the fleet agent, the server built into
`auth.json`, no join token). Then:

```bash
tools/fleet-demo.sh admin login          # admin / admin
tools/fleet-demo.sh admin passwd         # required before anything else
tools/fleet-demo.sh admin devices        # the clock, unclaimed, with its claim_code
tools/fleet-demo.sh admin claim K7QF-29XM --group home   # the code on Settings -> Fleet
tools/fleet-demo.sh push 0.2.0           # build, upload, assign: Fleet shows 0.2.0
tools/fleet-demo.sh down                 # (reset: also forget the server's data)
```

## Before the fair

- Laptop: the fleet server (aember-fleet's README, "Server"), on the
  booth's own Wi-Fi router (no venue network needed). `release.key` stays
  on the laptop, never on the server.
- Both clocks: aember-auth + the fleet agent in the board overlay, the
  server in `auth.json` and no join token: on first start each shows its
  claim code (Settings -> Fleet); claim both into group `booth`
  (`aember-fleet claim <code> --group booth`, or on stage: claiming is a
  good opening). `etc/aember/fleet/fleet.json` with
  `"health_seconds": 20`. A/B on (`etc/aember/update.json`, aember's
  doc/system-updates.md) with `aember-updated` in `services.json`.
- Three clock releases built and signed beforehand (`aember-cli/run.py all
  -a aarch64-poky-linux`, then upload with `--release-key release.key`):
  - **v2**: a visible change, e.g. a different accent colour (`kAccent` in
    `src/ui.cpp`) or a new city in `Cities()`.
  - **v3, broken on purpose**: `"command": ["/usr/bin/aember-clock",
    "--show", "nope"]` in `aember-container.json` (exits at once with
    status 2).
  - A system image (`aember app pack` + `.aember-os`) one version newer than
    what the clocks run.
- Practise each act twice on the morning of the fair.

## Act 1: an update over the air (2 min)

```bash
aember-fleet upload aember-clock-v2.aember --container aember-clock --version 2 \
    --arch aarch64-poky-linux --release-key release.key
aember-fleet assign aember-clock 2 --group booth
aember-fleet devices          # both report 2 within the agent's poll
```

Say: signed twice (the fleet's release signature, the package's own);
the device verifies both; the old version stays on disk until the new one
is healthy.

## Act 2: a bad release rolls back by itself (3 min)

```bash
aember-fleet upload aember-clock-v3.aember --container aember-clock --version 3 \
    --arch aarch64-poky-linux --release-key release.key
aember-fleet assign aember-clock 3 --group booth
```

The screen goes dark for a moment, the container keeps failing, and after
`health_seconds` (20 s) the agent asks containerd to roll back: v2 is back
and `aember-fleet devices` shows the failed attempt. Then `assign
aember-clock 2` to clean up.

Say: nobody had to touch the device; the update was saved as pending
before the install, so even a power cut here ends in v2 (the TLA+ model in
aember-fleet's `spec/tla/` checks exactly that).

## Act 3: pull the plug during a system update (4 min)

```bash
aember-fleet upload aember-os-<version>.aember-os --container aember-os \
    --version <version> --arch aarch64-poky-linux --release-key release.key
aember-fleet assign aember-os <version> --device <demo clock>
```

1. While the agent writes the other slot (`aember-fleet devices`: system
   `writing`/`trial`), **pull the power cable**. Plug it back in: the clock
   boots the old slot in seconds, the half-written slot is never booted.
2. Assign again and let it finish: the clock reboots into the new slot on
   trial, aember-updated commits it once aember is up.
3. Optional: a system image whose `/usr/bin/aember` fails; the trial
   boot uses its tries and the initramfs goes back to the good slot.

Say: no systemd, no shell scripts at boot; the clock is up in about 3 s;
the A/B state lives on the data partition and is replaced atomically.

## Afterwards

- Reset: `aember-fleet assign aember-clock 2 --group booth`; for a clean
  slate, reflash the SD card (`aember rpi flash`).
- The gift clock joins the fleet only with its owner's OK; it shows how long
  a device has run with how many updates.
