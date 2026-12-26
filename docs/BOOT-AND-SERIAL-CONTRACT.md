# Boot sequence, serial contract, and M1 feature list

## 1. Boot sequence (8 steps) and serial anchors

Anchors below are pre-registered: a Wokwi/QEMU/hardware run can be judged
against them verbatim (same discipline as tests 005/006).

| Step | Content | Serial anchor |
|---|---|---|
| 1 | Console + OS banner | `[BOOT] step 1/8 console ready (115200)` then `[BOOT] os: <BRAND_NAME> OS (firmware 0.1.0-m1)`, `[BOOT] brand: ...`, `[BOOT] model: ... device: ... id: ...` |
| 2 | Hardware profile report | `Board id: c3-ssd1306`, `chip: ESP32-C3 flash: 4194304 bytes`, `CPU freq (MHz): 160`, `pins: SDA=4 SCL=5 (<status>)` |
| 3 | I2C bring-up + scan | `[I2C] bus on SDA=4 SCL=5`, `[I2C] device at 0x3C` |
| 4 | Display HAL init | `[BOOT] display ready: SSD1306 128x64 I2C@0x3C` |
| 5 | Boot screen (logo + BOOT_SCREEN_TEXT) | `[BOOT] boot screen: KAQJ ROBO (classic-dark theme)` |
| 6 | Input subsystem | `[BOOT] input: touch ready on GPIO6 (<status>)`, `[BOOT] input: gyro not present (optional) (none)` |
| 7 | NVS settings + face engine | `[BOOT] face engine started (auto sequence)` |
| 8 | Home screen entry | `[BOOT] home screen ready` |

Degraded path (no OLED / bus dead): `[I2C] no devices found` ->
`display init failed` -> `face engine NOT started` -> `[BOOT] heartbeat:
headless mode, serial commands active` every 2 s. Serial commands keep
working - the verified headless behavior.

## 2. M1 features

| Feature | Implementation |
|---|---|
| ESP32-C3 + ESP32-S3 | 4 board targets in `firmware/platformio.ini` |
| SSD1306 + SH1106 | DisplayHAL backends; SSD1306 = simulation-verified lineage, SH1106 = datasheet-derived, compile-verified / hardware-pending |
| Boot & hardware detection | 8-step sequence, I2C scan, graceful headless degradation |
| Animated home face | Face Engine ported verbatim from tests 005/006 |
| Vertical main menu | `MenuModel` (pure) + renderer; TAP=next, HOLD=select |
| Touch + optional gyro | `TouchInput` (TTP223 digital, test-005 convention) + `GyroInput` (profile-gated, MPU-6050 register set) |
| Settings | contrast, sleep timeout, auto emotions, About; NVS-persisted |
| Clock | offline soft clock, seeded from build time, `time_set` sync |
| Basic game | "Jump": one-button arcade, deterministic physics (host-tested) |
| Sleep & wake | soft sleep (panel 0xAE) from menu/timeout; touch/gyro/serial wake |
| Hardware profiles | `config/profiles/*.json` -> generated compile-time profiles |
| Existing emotion/action functionality | 9 emotions + 7 actions serial protocol preserved verbatim |

## 3. Serial contract (115200 baud, Newline)

**Baseline (preserved, tests 005/006):**
- Emotions: `neutral` `happy` `angry` `sad` `surprised` `suspicious`
  `sleepy` `love` `confused` - ack `Command executed: <cmd>`
- Actions: `dance` `sleep` `wake` `look_left` `look_right` `blink` `auto`
- Unknown input: `Unknown command!` + baseline help lines (verbatim)

**Additive OS commands (M1):** `info`, `help`, `time_set <unix>`,
`contrast <0-255>` - same ack line. Face commands switch the shell to the
home screen so the requested emotion is visible (documented additive
behavior; protocol semantics unchanged).

## 4. Touch input model (single button + optional gyro)

| Context | TAP | HOLD |
|---|---|---|
| Home face | happy reaction (test-005 behavior) | open menu |
| Menu | next item | select item |
| App | app action (jump / adjust / toggle) | exit to menu |

Gyro tilt maps to UP/DOWN (menu navigation, settings adjustment) when the
profile declares a gyro and the device ACKs on the bus.
