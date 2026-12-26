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

## The case

`cad/aember-clock.scad` (OpenSCAD, parametric) → `cad/build.py` writes
`cad/stl/front.stl`, `cad/stl/back.stl` (print them) and
`cad/aember-clock.gltf` (the assembled clock in colour, with the clock face
on the screen). In VS Code: open it, then **glTF: Preview 3D Model**
(Alt+G, from the glTF Tools extension the dev container installs).
`cad/aember-clock.glb` is the same model as one binary file, for other
viewers.

## Hardware

The case is drawn for the first option below. Prices are rough retail
(end of 2026, one unit; they move, Pi prices rose with memory prices).

| Part | 3.5" build (the case today) | 7" build (bigger screen) |
|---|---|---|
| Board | Raspberry Pi Zero 2 W: 4× Cortex-A53, 512 MB, Wi-Fi 2.4 GHz, Bluetooth 4.2 (~$15–18) | the same |
| Screen | 3.5" SPI TFT 480x320, touch (~$12–20) | 7" HDMI IPS 1024x600, capacitive USB touch (~$35–45) |
| Sound | MAX98357A I2S amplifier + 3 W speaker (~$5–7) | the same |
| Clock offline | DS3231 RTC (~$2–3, optional) | the same |
| Storage, power | 8–16 GB microSD, 5 V 2.5 A USB supply (~$10–13) | 5 V 3 A (the screen draws ~0.5 A) |
| Case | PLA, ~100 g (~$2–4) | PLA, ~250 g (~$5–8), new model |
| **Total** | **≈ $50–65** | **≈ $75–90** |

Why the Zero 2 W: the cheapest board with Wi-Fi and Bluetooth that aember
already supports (aarch64, Broadcom like the Pi 4; aember-resources ships
its Wi-Fi driver). Cheaper Linux boards (Luckfox Pico, Milk-V Duo: 64–256
MB) or ones with more for the money (Orange Pi Zero 2W, Radxa Zero 3W:
1 GB, Wi-Fi 5) would each need a new aember board port. Microcontrollers
(ESP32) can't run Linux, so not aember.

The 7" screen goes on the Zero 2 W's mini-HDMI (the board has no DSI
port) and its touch on the USB port (OTG adapter); Qt's evdev input reads
it like QEMU's tablet. The SPI screen needs a kernel overlay instead.

Online: Wi-Fi (home network, or the phone's Wi-Fi hotspot) works with
aember's `wifi` package; that is enough for the weather and for
aember-fleet. Internet through the phone over Bluetooth (BT tethering,
PAN) needs BlueZ and the `bnep` kernel module in aember-resources: not
there yet. Either way a first-boot Wi-Fi setup screen is still to do.

## Status

Works: the app (clock, weather, alarm, settings), its unit tests, the
case model, and the clock inside aember on QEMU (x64, aarch64), clickable.
Still to do (aember's open items list): Zero 2 W board support, the
display/touch/sound/RTC drivers, the alarm sound, HTTPS for the weather,
Wi-Fi setup and dimming, a test print against the real screen.

Details: [AGENTS.md](AGENTS.md).
