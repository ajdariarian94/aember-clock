# aember-clock

A touch-screen alarm clock with the weather, as a container for
[aember](https://github.com/ajdariarian94/aember)
([website](https://ajdariarian94.github.io/aember-website/)): the time, the
date, today's weather from [Open-Meteo](https://open-meteo.com) (free, no
key), an alarm with snooze, and settings (city, 12/24 h). aember's
reference device: a Raspberry Pi Zero 2 W, a 3.5" 480x320 touch display and
a small speaker in a 3D-printed case.

```
 Nuremberg                                   🔔 07:30
  08:42 16                        ┌──────────────┐
                                  │     ☁        │
  Saturday, 26 December           │     8°       │
                                  │   Overcast   │
                                  │  H 9°  L 7°  │
 ┌─────────── Alarm ───────────┐ ┌──── Settings ───┐
```

## Build and run

In the dev container (`.devcontainer/`, aember's image; it mounts the
whole workspace, so the sibling `aember` checkout and its SDKs are used):

```bash
aember-cli/run.py test                          # unit tests (x64 SDK)
aember-cli/run.py all -a aarch64-poky-linux     # build, pack → build/aember-out/
tools/qemu-demo.sh                              # in aember on QEMU (x64): click the window
tools/qemu-demo.sh -a aarch64-poky-linux        # the same on aarch64
tools/qemu-demo.sh --check [-a ARCH]            # headless: boots, clicks "Alarm", checks
```

The CLI here is `aember-cli/run.py` (aember's own `aember` command is only
installed in aember's dev container).

On a PC: `build/configure/.../aember-clock --offline --screenshot out.png --quit`.

## The case

`cad/aember-clock.scad` (OpenSCAD, parametric) → `cad/build.py` writes
`cad/stl/front.stl`, `cad/stl/back.stl` (print them) and
`cad/aember-clock.glb` (the assembled clock in colour, with the clock face
on the screen: open it in VS Code with the glTF Tools extension).

Details: [AGENTS.md](AGENTS.md).
