# MDeck Gauges 0.8.16

> Status 2026-12-19: 0.8.14 is the catalogue beta (merged/released via NBTFoundry community-apps PR #24, crash fix car-tested). 0.8.16 (audit fixes + SaveWriter off-main-thread saves) is not yet car-tested as packaged; catalogue pin updates only after car test.

Live, read-only twin-dial gauges for NBT EVO (QNX 6.5, ARMv7) head
units, built on the NBTFoundry SDK. A native QNX program (diagnostic
access needs native; module/guest cannot), 1440x540.

Three fixed pages, three channel columns each. Every twin channel is
a tight Bank 1 (ECU 0x12) / Bank 2 (ECU 0x13) pair of large circular
dials with a delta pill underneath. **The twin DMEs are always shown
separately and never averaged, merged or copied across banks.**
Oil pressure is the one exception: it has a single sensor on DME1
(0x12, DID 586F). DME2 (0x13) answers the same DID with a slave
substitute value (observed 7 psi against a true 41 psi), so 0.8.7
polls 586F on 0x12 only and shows one big dial (radius 126) labelled
DME 12 with a SINGLE SENSOR pill -- no Bank 2 dial, no delta, peak
from DME1 only.

**Single-DME powertrains are supported automatically.** OPTIONS ->
DME MODE is Auto (default) / Twin / Single, also a declared
live-setting. In Auto both DMEs are probed each cycle; DME2 (0x13)
counts as absent only after 4 consecutive no-answers while DME1
(0x12) answered, so a dead gateway never collapses the layout, and
DME2 answering again restores twin immediately. Single layout shows
one big dial per channel from the present DME with a SINGLE DME pill
(no dead Bank 2 dial, no delta pill); the absent DME is reprobed
every 5 s instead of timing out every read. Forced Single skips DME2
entirely; forced Twin always probes and shows both banks.

- Page 1, Engine: Boost / Oil Temp / Coolant
- Page 2: Intake Temp / Oil Pressure (single sensor, DME 0x12) / Trans Temp (single, EGS 0x18)
- Page 3, Fuelling: Lambda / Rail Pressure / Voltage (single, BDC 0x40)

The header strip shows gear, speed and effective RPM (twin-DME
diagnostic primary, higher bank, never averaged; car-data fallback)
from iDrive car data. Session peaks are hidden by default and can be
shown from OPTIONS. Stale readings (older than 3 s, or a failed
diagnostic read) expire to `--` instead of freezing.

## Screenshots

Simulator renders (1440x540):

| ![Engine gauges](screenshots/gauges-sim-page1.png) | ![Oil pressure, single sensor](screenshots/gauges-oilpress-single-sensor.png) |
|---|---|
| *Page 1 — boost, oil temp and coolant* | *Oil pressure — single sensor on DME1* |
| ![Fuelling gauges](screenshots/gauges-sim-page3.png) | ![Settings](screenshots/gauges-settings.png) |
| *Page 3 — lambda, rail pressure and voltage* | *OPTIONS — peaks, units and DME mode* |

## Read-only, and scaling is unproven

This app only reads. The signed policy in `release/package.args`
grants diagnostic **read** access to ECUs 0x12, 0x13, 0x18 and 0x40,
and the code issues UDS 0x22 reads only: no writes, no routines, no
control, no fault-code clearing.

**DID scaling is unproven.** The decodes below are candidates that
have not been validated against known references on a car. Treat
every value as indicative until you have validated it on your car.
Sentinel, wrong-length and out-of-range replies are rejected and
shown as `--`, never clamped or substituted.

| Channel | ECU | DID | Candidate decode |
| --- | --- | --- | --- |
| Boost | 0x12/0x13 | 4205 (+4201 baro) | raw/128 kPa abs - baro raw/256 |
| Oil temp | 0x12/0x13 | 5822 | u8 - 60 C |
| Coolant | 0x12/0x13 | 4300 | s16 x 0.1 - 273.14 C (2-byte only) |
| Intake temp | 0x12/0x13 | 580F | raw x 0.75 - 48 C |
| Oil pressure | 0x12 only (single sensor) | 586F | u16 x 0.001 bar |
| Rail pressure | 0x12/0x13 | 56D7 | raw x 0.02 bar |
| Lambda | 0x12/0x13 | 5889 | raw x 16/65536 |
| Trans temp | 0x18 | 6000 | u8 - 40 C |
| Voltage | 0x40 | DAD6 | u16/10 V |

Speed from car data (`driving.speedActual`) is labelled km/h; its
unit is unconfirmed. Car-data temperature/RPM values are a single
pair and are never copied into either bank.

Gauges 0.8.14 was car-tested proven on the F90 (2026-12-19);
0.8.15 adds audit/polish fixes and is not yet car-tested as packaged.
See `release/notes/0.8.15.md`.

## Capabilities (release/package.args)

Bridge 1.20, app id `mdeck-gauges`, compat `nbt_6.5_armv7`.

- Required (`--bridge-uses show,controller`): `show` draws the
  1440x540 UI; `controller` is the wheel/tilt/push/BACK/OPTION/MENU
  fallback that drives everything when touch is absent.
- Optional (`--bridge-optional status,live-settings,diag,car-data,touch`):
  the app still launches if a manager/unit lacks any of these.
  - `diag` (`12:read,13:read,18:read,40:read`): the gauge values.
    Read-only, as above.
  - `car-data` (`engine.RPMSpeed`, `engine.temperature`,
    `driving.speedActual`, `driving.gear`, `driving.mode`): header
    gear/speed/RPM strip and RPM fallback.
  - `touch`: tap/swipe navigation and settings editing.
  - `live-settings`: units, delta alert, warnings and peaks editable
    from the manager/phone, mirroring the on-car OPTIONS rows.
  - `status`: a short status line (effective RPM or no-data + page).

## Controls and settings

Main screen: tap for next page, tap a page dot for that page, swipe
to change page; wheel/tilt/push also cycle pages. OPTIONS (footer
pill or OPTION button) opens settings: units (Metric / Canada
psi-C-km/h, the default / Imperial), delta alert, warning
thresholds, show peaks, reset peaks, reset defaults. Reset rows arm
on first push/tap and fire on the second. Settings persist atomically
in the app data directory; a missing or corrupt file falls back to
defaults. Exit with MENU, Back on the main screen, or the EXIT
button. Mock/sim data exists only in the desktop simulator build;
the QNX binary contains no sim code (the Makefile asserts this).

## Build

Host tests and simulator renders need only a C++ compiler, Python 3
and Pillow:

```sh
make test   # unit tests + package.args policy guard
make sim    # renders screenshots/*.png from sim data
make icon   # regenerates release/icon.png
```

The QNX payload needs the NBTFoundry SDK and its toolchain. Defaults
follow the SDK convention: an SDK checkout at `../sdk` (the exact
commit is pinned in `release/sdk.ref`) with the toolchain installed
by `make toolchain` in the SDK at
`../sdk/toolchain/nbt-toolchain-1.3.0`:

```sh
make qnx    # -> build/mdeck-gauges-qnx
```

Override either path if your layout differs:

```sh
make qnx NBT_SDK_DIR=/path/to/sdk \
         NBT_TOOLCHAIN=/path/to/nbt-toolchain-1.3.0
```

An unsigned local binary is not a signed package; packaging/signing
goes through the NBT Manager release flow with
`release/package.args`.

## Licence

MPL-2.0, Copyright (c) 2026 Moe Ali; see `LICENSE`. The embedded
font atlas (`src/font.hpp`, generated by `tools/make_font.py`) is
Noto Sans under the SIL Open Font License 1.1; see
`FONT-LICENSE.txt`. The icon and header mark are original artwork
drawn from shapes (`tools/make_icon.py`, `src/render.hpp`); see
`release/ICON-LICENSE.md`. No third-party logos or trademarks are
used, and no endorsement by any vehicle or head-unit manufacturer is
implied.
