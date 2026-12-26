# What to buy (5" build)

One clock. For two (one to give away, one for demos) buy everything twice.
Prices are rough retail at the end of 2026 and move; the case
(`cad/aember-clock.scad`) is drawn for exactly these parts.

## Parts

| # | Part | Pick | Why this one | ≈ Price |
|---|---|---|---|---|
| 1 | Board | **Raspberry Pi Zero 2 W** (without header, or "WH" with one) | 4× Cortex-A53, 512 MB, Wi-Fi 2.4 GHz + Bluetooth 4.2 on board; aember's aarch64 build | $15–18 |
| 2 | Screen | **Waveshare 5inch HDMI LCD (H)**: 800x480 IPS, 5-point capacitive touch, tempered glass | HDMI + USB touch need no screen driver; Waveshare documents a PWM backlight mod (see "Dimming") | $40–50 |
| 3 | HDMI cable | Mini-HDMI (Pi) to HDMI (screen), **flat FPC ribbon kit, 10–20 cm** (or a short slim cable with 90° plugs) | a normal cable doesn't bend into the 25 mm behind the screen | $6–10 |
| 4 | Touch cable | Micro-USB OTG (Pi's USB port) to the screen's touch port: **short, 10–15 cm**; check the screen's port (micro-USB or USB-C) before ordering | the touch is a USB device; it also powers the screen | $3–5 |
| 5 | Amplifier | **MAX98357A I2S** 3 W class-D breakout (Adafruit 3006 or a clone) | digital audio straight from the Pi's pins, no sound card | $4–7 |
| 6 | Speaker | **28 mm, 4–8 Ω, 2–3 W**, ≤ 6 mm deep | fits the ring under the top grille | $2–4 |
| 7 | Clock without internet | **DS3231** mini RTC module (for the Pi, with CR1220/LIR2032 cell) | keeps the time across power cuts without Wi-Fi; optional | $2–4 |
| 8 | Storage | **microSD 16 GB**, A1, a known brand (SanDisk, Samsung) | aember's image is small; brand cards survive power cuts better | $5–7 |
| 9 | Power | **5.1 V 2.5 A micro-USB supply** (the official Pi one) | the Pi plus the screen's backlight (~0.5 A) | $8–10 |
| 10 | Wires | Female-female Dupont jumpers, 10 cm (amp, RTC, PWM: about 10) | no soldering on the Pi if it has a header | $2–3 |
| 11 | Screws, feet, foam | **4× M3x10 self-tapping** (plastic), **4× M2.5x5 self-tapping** (the Pi), **4× 8 mm rubber feet**, **1 mm foam tape** (strip for the screen's rim) | the case: screws join the shells, the foam presses the screen | $3–5 |
| 12 | Case | PLA or PETG, ~125 g (front and back, `cad/stl/`; [PRINTING.md](PRINTING.md)) | PETG if it stands in a sunny window | $4–6 |

**Total ≈ $95–130** for one clock (the screen is most of it).
Tools: soldering iron (amp/RTC headers, the PWM mod), small screwdriver,
a 3D printer (or a printing service).

## Power

Mains stays outside the case: a certified wall adapter (Germany: the
official Raspberry Pi 5.1 V 2.5 A micro-USB supply, EU plug, CE marked,
e.g. from Berrybase or Reichelt) and its 1.5 m cable come in through the
floor to the Pi's "PWR" port. Inside everything is 5 V and below:

| Part | Fed from | Current |
|---|---|---|
| Pi Zero 2 W | PWR port | 0.3–0.6 A |
| Screen (backlight, touch) | the Pi's USB port, through the OTG cable | ~0.5 A at full brightness, less dimmed |
| Amplifier | 5 V (pin 2) | up to ~0.6 A, only while the alarm rings |
| RTC | 3.3 V (pin 1) | almost nothing |

Peak about 1.8 A, so the 2.5 A supply has room. A thin no-name cable or a
5.0 V phone charger causes undervoltage (random resets): use the official
supply. Average draw about 3–4 W: roughly 30 kWh, about 10 € a year.

Power cuts: aember is made to have its plug pulled at any time, the
settings are saved atomically, and the DS3231 keeps the time. During the
cut the clock is off and can't ring, like any plug-in alarm clock; a UPS
HAT for the Pi Zero with a small Li-ion cell (~$20) would bridge it
(optional, not in the case today).

## Dimming (do this before closing the case)

The screen's backlight is dimmed by the Pi over PWM: Waveshare's
"PWM control backlight" manual (5inch HDMI LCD (G)/(H)) says to remove a
22 Ω resistor on the screen's board and wire its pad to a Pi PWM pin.
The manual uses GPIO 18, but the amplifier needs that pin (I2S), so use
**GPIO 13** (pin 33, the second PWM channel). Then the clock sets the
brightness itself (dark at night). Check the resistor on your board revision against the manual first;
without the mod the screen has only its own buttons (no night dimming).

## Wiring (Pi Zero 2 W pins)

| From | To (Pi pin) |
|---|---|
| Screen HDMI | mini-HDMI (FPC cable) |
| Screen touch USB | the inner micro-USB ("USB", not "PWR") via the OTG cable |
| Screen PWM pad (after the mod) | GPIO 13 (pin 33) |
| MAX98357A VIN / GND | 5 V (pin 2) / GND (pin 6) |
| MAX98357A BCLK / LRC / DIN | GPIO 18 (pin 12) / GPIO 19 (pin 35) / GPIO 21 (pin 40) |
| DS3231 VCC / GND / SDA / SCL | 3.3 V (pin 1) / GND (pin 9) / GPIO 2 (pin 3) / GPIO 3 (pin 5) |
| Power | the micro-USB "PWR" port, through the case floor |

## What aember has for these parts

Prepared on local branches (aember-resources `feature/kernel-features`,
aember `feature/rpi-zero-2-w`), built, not yet tried on the board:

| Part | How |
|---|---|
| Pi Zero 2 W boot | the same SD image as the Pi 4: `config.txt` `[pi02]` loads `bcm2837-rpi-zero-2-w.dtb`; its firmware (bootcode.bin, start.elf, fixup.dat) pinned |
| USB touch | kernel modules `dwc2` (host) + `hid-multitouch` |
| HDMI | VC4, as on the Pi 4 |
| Wi-Fi | `brcmfmac` + the Zero's CYW43436/43430b0 firmware in the `wifi` package |
| Bluetooth | modules `bluetooth`, `hci_uart`, `bnep`; `bluetooth` package (bluetoothd with PAN, firmware), driven over D-Bus |
| Sound | modules for I2S + MAX98357A, overlay `aember-max98357a` (card `aember-speaker`), `sound` package; the clock plays without libasound |
| Backlight | `pwm-bcm2835` + `pwm_bl`, overlay `aember-pwm-backlight` (GPIO 13); the clock's brightness and night dimming |
| RTC | `i2c-bcm2835` + `rtc-ds1307`, overlay `aember-ds3231` |

Image for the clock (after aember-resources v0.1.18 is released):

```bash
aember app pack --architecture aarch64-poky-linux --board rpi-zero2w-clock
aember rpi image --overlay aember-max98357a --overlay aember-pwm-backlight --overlay aember-ds3231
aember rpi flash --device /dev/sdX
```

Wi-Fi set up on the clock itself (Settings → Wi-Fi: scan, pick, type the
password): the board's wpa_supplicant keeps what the clock adds in a
writable file. In the board's rootfs overlay:

- `etc/aember/network.json`: `{"name": "wlan0", "mode": "dhcp", "required": false}`
- the `wpa_supplicant` service with
  `"args": ["-i", "wlan0", "-D", "nl80211", "-c", "/var/lib/aember-wifi/wpa_supplicant.conf"]`
- `var/lib/aember-wifi/wpa_supplicant.conf` (the data partition: kept
  across updates):

  ```
  ctrl_interface=/run/wpa_supplicant
  update_config=1
  country=DE
  ```
