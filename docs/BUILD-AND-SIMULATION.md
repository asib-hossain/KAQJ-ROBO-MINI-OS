# Build and simulation downloads

## Download a firmware BIN

1. Open the repository's **Actions** tab.
2. Open the latest **build-firmware** run for the feature branch.
3. Under **Artifacts**, download the artifact matching your exact board + display:
   - `firmware-c3-ssd1306`
   - `firmware-c3-sh1106`
   - `firmware-c3-super-mini-ssd1306`
   - `firmware-c3-super-mini-sh1106`
   - `firmware-c3-super-mini-sh1106-pam8403`
   - `firmware-esp32-devkit-v1-ssd1306`
   - `firmware-esp32-devkit-v1-sh1106`
   - `firmware-s3-ssd1306`
   - `firmware-s3-sh1106`
4. Extract the ZIP. It contains `firmware.bin`, `firmware.elf`, and `BUILD-INFO.txt`.

Each artifact is built for exactly one PlatformIO environment. Do not flash a BIN
built for a different chip or display profile.

`firmware-c3-super-mini-sh1106-pam8403` additionally carries the PWM audio output
for a PAM8403 analog amplifier (GPIO7; wiring in BOARD-SUPPORT.md). It ships no
simulation bundle: there is no SH1106 or analog-amplifier simulator model, so this
target is build-verified only and must be validated on physical hardware.

## Select one target manually

After this workflow is available on the repository's default branch, use
**Actions → build-firmware → Run workflow** and choose the exact target from the
dropdown. The workflow_dispatch selector is intentionally one target at a time.
For now, feature-branch pushes build all eight targets and publish separate
artifacts so you can download the one you need without merging this branch.

## Wokwi simulation

The `firmware-c3-ssd1306` artifact also includes a `simulation/` folder with
`diagram.json`, `wokwi.toml`, and instructions. It is the currently supported
simulation harness: ESP32-C3 DevKitM-1 + SSD1306 + TTP223 on the repository's
validated pin map.

Open the extracted `simulation` folder as a Wokwi project using the Wokwi VS
Code extension or Wokwi CLI. The CLI requires your own Wokwi account/token.
The simulator bundle uses the matching `firmware.bin` and `firmware.elf`
from the same artifact.

The other eight targets are build artifacts, not yet independently validated
Wokwi board/display simulations. SH1106 and the other board combinations must
not be labelled simulation-verified until their simulator models and wiring
are tested.

## Hardware flashing caution

`firmware.bin` is the application image for the selected target. Follow the
board-specific flashing procedure and use the matching flash/partition settings.
A successful compile or Wokwi run does not prove the physical board pinout.
