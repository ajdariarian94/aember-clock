# aember-clock

A touch-screen alarm clock with the weather, as a container for
[aember](https://github.com/ajdariarian94/aember)
([website](https://ajdariarian94.github.io/aember-website/)): the time, the
date, today's weather from [Open-Meteo](https://open-meteo.com) (free, no
key), an alarm with snooze, and settings (city, 12/24 h). aember's
reference device: a Raspberry Pi Zero 2 W, a 5" 800x480 touch screen with
dimmable backlight and a small speaker in a 3D-printed case.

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
aember test                          # unit tests (x64 SDK)
aember all -a aarch64-poky-linux     # build, pack → build/aember-out/
aember demo                          # in aember on QEMU (x64): click the window
aember demo -a aarch64-poky-linux    # the same on aarch64
aember demo --check [-a ARCH]        # headless: boots, clicks "Alarm", checks
aember cad                           # the case: cad/stl/*.stl, cad/aember-clock.gltf/.glb
aember --help
```

`aember` is `aember-cli/run.py` (the dev container links it, like aember's).

On a PC: `build/configure/.../aember-clock --offline --screenshot out.png --quit`.

## In a fleet

Every clock flashed from the same image (the fleet server built into
aember-auth's `auth.json`, no join token) registers itself on first start
and waits to be claimed: Settings -> Fleet shows its claim code, and
`aember-fleet claim <code>` adds it to a group, which then gets its updates.
`tools/fleet-demo.sh up` (any terminal with Docker, or the dev container)
tries it all on one machine (server in Docker,
clock in QEMU); DEMO.md has the steps.

## The case

`cad/aember-clock.scad` (OpenSCAD, parametric) → `cad/build.py` writes
`cad/stl/front.stl`, `cad/stl/back.stl` (print them) and
`cad/aember-clock.gltf` (the assembled clock in colour, with the clock face
on the screen). In VS Code: open it, then **glTF: Preview 3D Model**
(Alt+G, from the glTF Tools extension the dev container installs).
`cad/aember-clock.glb` is the same model as one binary file, for other
viewers.

## Hardware

**What to buy, wiring, and what aember still needs per part:
[hardware/BOM.md](hardware/BOM.md).** In short (≈ $95–130 for one):

- Raspberry Pi Zero 2 W: the cheapest board with Wi-Fi and Bluetooth that
  aember's aarch64 build targets (cheaper Linux boards have 64–256 MB or
  need a new board port; an ESP32 can't run Linux).
- Waveshare 5inch HDMI LCD (H): 800x480, capacitive touch over USB, no
  screen driver needed; dimmable at night after Waveshare's PWM mod.
- MAX98357A I2S amplifier + 28 mm speaker, DS3231 clock (optional),
  16 GB microSD, 5.1 V 2.5 A supply, a slim mini-HDMI cable.

The case (`cad/`) is 128 x 97 x 55 mm, two shells, four M3 screws; the
screen is clamped by the back shell's lip (no mounting holes needed).
Printing and assembly: [hardware/PRINTING.md](hardware/PRINTING.md).

Online: Wi-Fi (home network or the phone's hotspot) is enough for the
weather and aember-fleet. Internet through the phone over Bluetooth (PAN)
needs Bluetooth in aember's kernel and BlueZ: not there yet.

## Status

Works: the app (clock, weather over HTTPS, alarm, settings with brightness
and night dimming, Wi-Fi and Bluetooth setup, the fleet's claim code), its
unit tests (Bluetooth pairing against a fake bluetoothd), the case model,
and the clock inside aember on QEMU (x64, aarch64), clickable, also in a
local fleet. aember's Zero 2 W support is released (aember-resources
v0.1.18, board profile `rpi-zero2w-clock`). Prepared, not yet tried on the
board: the alarm sound, the backlight, Wi-Fi and Bluetooth on the Zero 2 W
(QEMU has neither). Still to do: a test print against the real screen.

Details: [AGENTS.md](AGENTS.md).
