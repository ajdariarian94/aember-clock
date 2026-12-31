# AGENTS.md

Guidance for AI coding agents working in **aember-clock**.

## What this repo is

A touch-screen alarm clock (time, date, weather, alarm, settings) packed as
an LXC container for aember, and the 3D-printed case of the device it runs
on (Pi Zero 2 W, Waveshare 5" 800x480 HDMI touch screen with PWM-dimmed
backlight, I2S amplifier + speaker, DS3231; `hardware/BOM.md`). Built like `../aember-monitor`: the SDK's minimal Qt (Core, Gui,
Network; linuxfb, offscreen), the shared CLI from the aember-build-helper
submodule. Siblings: `../aember`, `../aember-resources`.

## Layout

```
include/aember-clock/weather.h       Open-Meteo URL + lenient parser, WMO code → Sky/text
include/aember-clock/settings.h      Settings, the city list, JSON load/save (atomic)
include/aember-clock/alarm.h         Alarm: ring at the minute, snooze, auto-stop (pure)
include/aember-clock/ui.h            View, Buttons()/HitTest()/Paint(): the screens (pure)
include/aember-clock/clock-model.h   ClockModel: taps and ticks → state + effects (pure)
include/aember-clock/clock-window.h  QRasterWindow: timers, network, mouse/touch
include/aember-clock/platform.h      linuxfb or offscreen; evdev scan for absolute pointers
include/aember-clock/backlight.h     BacklightPercent (night dimming, pure) + sysfs writer
include/aember-clock/alarm-sound.h   AlarmPcm (the beeps, pure) + raw-ALSA player thread
include/aember-clock/wifi.h          scan results/join commands (pure) + wpa_supplicant client
include/aember-clock/fleet.h         aember-auth status (claim code) parser + socket query
include/aember-clock/bluetooth.h     BlueZ objects → phones (pure) + libdbus client (pair, PAN)
src/main.cpp                         flags, platform, input, fonts
tests/test_clock.cpp                 Qt Test
tests/fake-bluez.h                   a fake bluetoothd (D-Bus peer server) for BluezClient
cad/aember-clock.scad, cad/build.py  the case → cad/stl/*.stl, cad/aember-clock.gltf/.glb
tools/qemu_demo.py, tools/qmp.py     `aember demo`: the clock in a released aember on QEMU (window or --check)
tools/release.sh                     compile, pack and sign one version for a fleet
```

## How it runs

- Time: UTC plus the place's offset. Open-Meteo returns the offset
  (`timezone=auto`, DST included); until then the city's standard offset.
  No tzdata or ICU in the container.
- Weather every 15 min, retry after 60 s; HTTPS when Qt has a TLS backend
  (`TlsAvailable()`: aember-resources from v0.1.18 builds Qt with OpenSSL;
  the plugin, libssl/libcrypto and the CA bundle are installed only if the
  SDK has them), plain HTTP otherwise. DNS: aember-netd's `/etc/resolv.conf`, bound read-only.
- Settings: `/var/lib/aember-clock/settings.json` (bound from the device,
  kept across container updates). The city is stored by name.
- Input: linuxfb's evdev handlers. Qt's static discovery misses absolute
  pointers without BTN_TOUCH (QEMU's usb-tablet): main.cpp finds them and
  sets `QT_QPA_EVDEV_MOUSE_PARAMETERS=<dev>:abs`. `/dev/input` is bound.
- Wi-Fi: Settings → Wi-Fi lists what wpa_supplicant scanned (control
  socket `/run/wpa_supplicant/<if>`, bound in; replies come to an
  abstract address, which crosses the container's mount namespace since
  the clock has the host's network). A secured network opens the
  on-screen keyboard; Join sends ADD_NETWORK, SET_NETWORK (SSID in hex,
  quoted passphrase), SELECT_NETWORK, SAVE_CONFIG, then STATUS until
  COMPLETED (30 s). The board config needs `update_config=1` on a
  writable file (hardware/BOM.md). No wpa_supplicant: "not available".
- Fleet: Settings → Fleet shows aember-auth's status (`/run/aember-auth/auth.sock`,
  bound in, optional; asked every 10 s, every 2 s on that screen): the
  claim code while the device waits (`aember-fleet claim <code>`), then
  "Claimed" with its device id. No aember-auth: "Not set up".
- Bluetooth (Settings → Internet → Phone): bluetoothd over the D-Bus
  system bus (`/run/dbus`, bound in, optional; libdbus, used under the
  AFL-2.1: the SDK's Qt has no QtDBus). Scan (BR/EDR), tap a phone: Pair
  with the clock's agent (DisplayYesNo: the six digits on both screens,
  Same/Different), Trusted, then `Network1.Connect("nap")`: bnep0, which
  aember-netd takes an address on (the board's network.json). The phone
  needs Bluetooth tethering on. The phone is saved (`phone` in the
  settings) and reconnected every 30 s while its internet is gone;
  Forget unpairs it. BluezClient runs on its own thread (pending calls,
  the agent's replies) and hands out snapshots each tick. No bus or no
  adapter (QEMU, PC): "Bluetooth is not available".
- Back to the clock face after 60 s without a tap; the alarm stops by
  itself after 20 min.
- Backlight: `/sys/class/backlight/<first>/` (the aember-pwm-backlight
  overlay's pwm-backlight; its device dir is bound read-write into the
  container, optional). Settings brightness 10-100 %, night dimming
  (22:00 until the alarm or 07:00) to 5 %; a tap or the alarm lights it
  up. No backlight (QEMU, PC): logged, nothing written.
- Sound: the ALSA card named `aember-speaker` (aember-max98357a overlay),
  played through the kernel interface directly (`<sound/asound.h>`
  ioctls: the SDK has no libasound), 48 kHz S16 stereo, on a thread while
  ringing. No card: silent. Not yet heard on real hardware.
- `aember-clock [--settings F] [--offline] [--at UTC_S] [--show alarm|settings|fleet|bluetooth]
  [--screenshot F.png [--size WxH] [--quit]]`.

## Rules

- Same Qt rules as aember-monitor: no widgets/QML/OpenGL, no moc outside
  the tests (lambdas), drawing only in `ui.cpp` and pure; the tests render
  every screen at 320x240 to 1920x1080 and check that every button is
  inside the frame, apart from the others, and hit-tests to itself.
- Paint and HitTest share `Buttons()`: never place a button in one only.
- A test that pins down a fixed bug starts with `Regression: <the bug>`.
- C++23, `-Werror`, clang-format (Google, 80 columns); Python black.
- Before calling a change done: `aember-cli/run.py test` and
  `aember-cli/run.py demo --check`.
- This repository builds only the clock's `.aember`. Never build the OS here,
  or start a device or server without the clock: aember does the OS
  (`tools/fleet-device.sh`), aember-fleet the server (`tools/dev-server.sh`).
- The case: change `cad/aember-clock.scad`, run `cad/build.py` (needs
  `openscad`), commit the regenerated STL/glTF/GLB with it (glTF Tools
  previews only the .gltf). The screen is clamped, not screwed: check its
  outline, depth, visible-area position and connectors against the real
  part before printing. `cad/screen.png` is the clock rendered at 800x480.
