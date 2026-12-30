# Boot sequence, serial contract, and M1 feature list

## 1. Boot sequence (8 steps) and serial anchors

Anchors below are pre-registered: a Wokwi/QEMU/hardware run can be judged
against them verbatim (same discipline as tests 005/006).

| Step | Content | Serial anchor |
|---|---|---|
| 1 | Console + OS banner | `[BOOT] step 1/8 console ready (115200)` then `[BOOT] os: <BRAND_NAME> OS (firmware 0.2.0-m1)`, `[BOOT] brand: ...`, `[BOOT] model: ... device: ... id: ...` |
| 2 | Hardware profile report | `Board id: c3-ssd1306`, `chip: ESP32-C3 flash: 4194304 bytes`, `CPU freq (MHz): 160`, `pins: SDA=4 SCL=5 (<status>)` |
| 3 | I2C bring-up + scan | `[I2C] bus on SDA=4 SCL=5`, `[I2C] device at 0x3C` |
| 4 | Display HAL init | `[BOOT] display ready: SSD1306 128x64 I2C@0x3C` |
| 5 | Boot screen (logo + BOOT_SCREEN_TEXT) | `[BOOT] boot screen: KAQJ ROBO (classic-dark theme)` |
| 6 | Input subsystem | `[BOOT] input: touch ready on GPIO6 (<status>)`, `[BOOT] input: gyro not present (optional) (none)` |
| 7 | NVS settings + the Dasai Mochi face engine (0.6.3: the only engine) | `[BOOT] face engine: dasai-mochi (Default: default)` |
| 8 | Home screen entry | `[BOOT] home screen ready` |

Degraded path (no OLED / bus dead): `[I2C] no devices found` ->
`display init failed` -> `[BOOT] face engine: dasai-mochi (headless: no panel)` -> `[BOOT] heartbeat:
headless mode, serial commands active` every 2 s. Serial commands keep
working - the verified headless behavior.

Additive audio boot lines (after step 6 input lines, all profiles):

| Case | Serial line |
|---|---|
| Profile without audio | `[BOOT] audio: none (profile)` |
| PWM audio initialized | `[BOOT] audio: pwm ready on GPIO7 (volume 100%, duty 512/1024)` (0.6.4: also logs the effective duty depth) |
| Init failed (continues) | `[BOOT] audio: init-failed (continuing without audio)` |

Profiles with PWM audio additionally emit one short boot beep after
`[BOOT] home screen ready` (never before the anchors above).

## 2. M1 features

| Feature | Implementation |
|---|---|
| ESP32-C3 + ESP32-S3 | 4 board targets in `firmware/platformio.ini` |
| SSD1306 + SH1106 | DisplayHAL backends; SSD1306 = simulation-verified lineage, SH1106 = datasheet-derived, compile-verified / hardware-pending |
| Boot & hardware detection | 8-step sequence, I2C scan, graceful headless degradation |
| Animated home face | 0.6.3: Dasai Mochi ONLY — full-screen 25-expression animation pack with the pet mood engine |
| Vertical main menu | `MenuModel` (pure) + renderer; 0.6.5: TAP=next, select = release in [600, 2000) ms, LONG_HOLD >= 2000 ms = back to the home face (no face rows in the menu) |
| Touch + optional gyro | `TouchInput` (TTP223 digital, test-005 convention) + `GyroInput` (profile-gated, MPU-6050 register set) |
| Settings | contrast, sleep timeout, volume, game sfx, About; NVS-persisted |
| Clock | offline soft clock, seeded from build time, `time_set` sync |
| Basic game | "Jump": one-button arcade, deterministic physics (host-tested) |
| Sleep & wake | soft sleep (panel 0xAE) from menu/timeout; touch/gyro/serial wake |
| Hardware profiles | `config/profiles/*.json` -> generated compile-time profiles |
| Serial face vocabulary | the tests-005/006 words are preserved verbatim; each maps to the nearest approved Dasai Mochi expression as a bounded, watchdog-protected preview |

## 3. Serial contract (115200 baud, Newline)

**Baseline words (preserved, tests 005/006) — 0.6.3 renderer:**
- Emotions: `neutral` `happy` `angry` `sad` `surprised` `suspicious`
  `sleepy` `love` `confused` (plus `curious` `excited` `shy` `relaxed`
  `playful`) - ack `Command executed: <cmd>`. Each word plays the
  NEAREST approved Dasai Mochi expression as a bounded serial preview
  (default, smile, angry, crying, shrink, look-left, sleepy, love,
  distracted, look-right, laugh, squint, sleepy, smirk) that returns
  to the Default face automatically (watchdog-protected).
- Actions: `dance`->music, `sleep`->sleepy, `wake`->Default,
  `look_left`->look-left, `look_right`->look-right, `blink`->Default,
  `auto`->Default (the mood engine owns autonomy).
- Unknown input: `Unknown command!` + baseline help lines (verbatim)

**Additive OS commands (M1):** `info`, `help`, `time_set <unix>`,
`contrast <0-255>` - same ack line. Face commands switch the shell to the
home screen so the requested expression is visible.

**Additive face diagnostics (0.6.2+):** `face` reports the engine
(always `dasai-mochi`), display owner, current expression, player
state/animation id/frame, mood phase/transient, watchdog state,
recovery counters and the last playback error.

**Additive audio commands:** `beep <hz>` (one 400 ms square-wave test tone,
20..20000 Hz) and `volume <0-100>` (runtime loudness, persisted to settings
across reboots) - same ack line; `audio: not present` on profiles without
audio. Volume defaults come from the hardware profile's `audio.volume` field
(0.6.4: actually implemented — the old build hardcoded 50 and the
passive-buzzer profile could never boot at its intended drive), then from
saved settings after the first change. 0.6.4 tone path: tones start with the
canonical `ledcWriteTone()` (50% symmetric square wave) and volume applies a
duty-depth correction (`pwmDutyFor`: profile ceiling clamped to 50% scaled by
volume); every tone ends with duty 0.

Settings boot anchors (step 7, additive):

| Case | Serial line |
|---|---|
| First boot (no saved settings) | `[BOOT] settings: first boot, defaults initialized` |
| Settings restored | `[BOOT] settings: restored from nvs` |
| Applied audio volume (0.6.4, PWM profiles only) | `[BOOT] audio: volume <0-100>% (duty <duty>/1024)` |

First boot never blocks or crashes: the defaults are applied immediately and
(where the NVS namespace can be created) written once, so the previous
fresh-flash `NOT_FOUND` window is resolved after the very first boot.

## 4. Touch input model (single button + optional gyro)

The HOME screen keeps the classic tap/hold contract; the MENU and APP
screens use the release-classified pattern language (TAP < 600 ms,
MEDIUM_HOLD 600-1200 ms, LONG_HOLD >= 1200 ms).

| Context | TAP | MEDIUM_HOLD | LONG_HOLD |
|---|---|---|---|
| Home face | 0.6.3: exactly ONE random Mochi reaction per contact (starts at contact start; silent) | — (HOLD, classic, fires at 600 ms while pressed) | long contact = part of the one-reaction-per-contact policy |
| Menu (0.6.5) | next item (silent) | select item (short confirm tone) | release >= 2000 ms (`TOUCH_MENU_BACK_MS`): back to the home face (silent). Release 1200-1999 ms: **select** (0.6.5 regression fix — 0.6.4 sent this band to the face, making apps unreachable) |
| App | app action (adjust / toggle / play test melody) | app secondary action (adjust / save) | return to menu (silent) |

Debounce and one-shot semantics live in the pure `TouchDecoder`
(host-tested): both edges are debounced (30 ms), HOLD fires exactly once per
press, and a sensor glitch or release chatter can never split one press into
a double selection. Every touch event also triggers a small visual feedback
menu highlight move. The home face and menu navigation are SILENT — only
meaningful events (selections, game feedback, wake chirps) sound the buzzer.
0.6.3: reactions are picked by the pet mood engine — one random approved
expression per physical contact (deduplicated across PRESS/TAP/long-contact
for momentary AND toggle TTP223), always returning to Default.

0.6.4 navigation note: the two duplicate face menu rows ("Face" and
"Faces") were removed. The menu's exit to the home face is the LONG_HOLD
back gesture (it replaces the removed "Face" row); the resting expression
is selected over the wire vocabulary (website `facePack.index` / serial
emotion words) — the on-device Faces selector app no longer exists.

0.6.5 navigation note (regression fix): the 0.6.4 adjustment classified
every menu release >= 1200 ms as the back gesture, so the natural
"hold ~1-2 s and release" select — the gesture all earlier releases
trained, because select used to fire at the 600 ms notch while the finger
was still down — landed on the Home Face and apps were unreachable. The
menu's select now covers every release in [600, 2000) ms and the
back-to-face gesture is the deliberate hold (>= 2000 ms, filling the menu
hold bar). The ladder is unchanged with increasing hold depths:
1200 ms exits an app, 2000 ms exits the menu. Routing decisions are the
pure, host-tested `os_core/shell_nav` module
(`tests/host/test_shell_nav.cpp` proves every menu row launches its
registered app, the back gestures, one-gesture-one-action and the
registry IDs).

Gyro tilt maps to UP/DOWN (menu navigation, settings adjustment) when the
profile declares a gyro and the device ACKs on the bus.
