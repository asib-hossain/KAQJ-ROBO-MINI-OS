# OOFROBOT MINI OS — Brand-Independent Robot Operating System (M1)

A small, offline-first robot OS for classic ESP32 / ESP32-C3 / ESP32-S3 boards with SSD1306
or SH1106 OLED displays. The OS core, HAL, apps and drivers are
**brand-independent**: brand name, model name, device name, logo, boot
screen text and home theme live in one configuration file and never in the
source code.

Current default identity (from `config/brand.json`): brand **OOFROBOT**,
model **QUBI** — changeable without touching OS code (see below).

## Repository layout

```
config/
  brand.json                  ← DEVICE IDENTITY & BRANDING (single source of truth)
  profiles/*.json             ← hardware profiles (chip, display, pins, touch, gyro)
firmware/
  platformio.ini              ← 8 board/display targets across classic ESP32, C3 and S3
  include/, src/              ← OS core, HAL, UI, apps (brand-free, scanned)
docs/
  ARCHITECTURE.md             ← module separation map + enforcement
  REBRANDING-GUIDE.md         ← how to change brand/model (and the recompile answer)
  BOOT-AND-SERIAL-CONTRACT.md ← 8-step boot anchors, feature list, serial protocol
  M1-VERIFICATION.md          ← build/test results, honest status
  LIMITATIONS.md              ← what is NOT yet proven
  BOARD-SUPPORT.md            ← board targets and validation status
  BUILD-AND-SIMULATION.md     ← downloadable BIN artifacts + Wokwi instructions
scripts/
  generate_config_headers.py  ← brand.json + profiles → generated C++ headers
  verify_config.py            ← proves the brand-independence constraint
simulation/c3-ssd1306/        ← Wokwi harness (diagram + degraded diagram)
tests/
  test-005-…, test-006-…      ← original Wokwi sketches (preserved, untouched)
  host/                       ← host unit tests (g++, 186 checks)
```

## Quick start

```bash
# 1. architecture verification (brand scan + config checks)
python3 scripts/verify_config.py

# 2. host unit tests (186 checks)
bash tests/host/run_host_tests.sh

# 3. firmware build (default: c3-ssd1306; add -e <target> for others)
cd firmware && pio run
pio run -e c3-sh1106 -e c3-super-mini-ssd1306 -e c3-super-mini-sh1106
pio run -e esp32-devkit-v1-ssd1306 -e esp32-devkit-v1-sh1106
pio run -e s3-ssd1306 -e s3-sh1106
```

Flash + monitor (hardware):
```bash
cd firmware && pio run -e c3-ssd1306 -t upload -t monitor
# Serial: 115200 baud, Newline
```

## Download a BIN and run simulation

See [docs/BUILD-AND-SIMULATION.md](docs/BUILD-AND-SIMULATION.md).
Feature-branch CI publishes a separate downloadable artifact for each of the
eight board/display targets. The C3 + SSD1306 artifact also contains the
currently validated Wokwi simulation bundle.

## Board support

See [docs/BOARD-SUPPORT.md](docs/BOARD-SUPPORT.md) for target IDs, wiring defaults, and validation status.

## Changing the brand or robot model

1. Edit `config/brand.json`:
   `BRAND_NAME`, `BRAND_SHORT_NAME`, `ROBOT_MODEL_NAME`, `DEVICE_NAME`,
   `BRAND_LOGO`, `BOOT_SCREEN_TEXT`, `HOME_SCREEN_THEME`.
2. Rebuild — a pre-build hook regenerates
   `firmware/include/os_config/brand_config_gen.h` automatically.
3. Verify: `python3 scripts/verify_config.py`.

No OS core, HAL, navigation, app or driver file changes — enforced by the
brand-literal scan. Details: `docs/REBRANDING-GUIDE.md`.

Adding a hardware variant (new board/model): add
`config/profiles/<id>.json` + one `[env:<id>]` block in
`firmware/platformio.ini`.

## Serial console (115200, Newline)

Baseline (preserved from tests 005/006):
- Emotions: `neutral` `happy` `angry` `sad` `surprised` `suspicious`
  `sleepy` `love` `confused` · `auto` (resume sequence)
- Actions: `dance` `sleep` `wake` `look_left` `look_right` `blink`

Additive OS commands (M1):
- `info` — device identity, board, display
- `time_set <unix_epoch>` — set the clock
- `contrast <0-255>` — display contrast (persisted)
- `help` — command list

Input: TAP = advance / happy reaction / game jump; HOLD = select / open menu
/ exit app. Gyro tilt navigates when a gyro is present in the profile.

## Safety rules honored by this tree

- Feature-branch workflow; no direct `main` commits, no merges, no deploys.
- Existing tests preserved byte-identical.
- No cloud / internet dependency in the firmware (offline soft clock, NVS
  settings, no OTA, no telemetry).
