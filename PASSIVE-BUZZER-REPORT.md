# REPORT — Passive Buzzer Hardware Update (`c3-super-mini-sh1106-passive-buzzer`)

**Date:** 2026-12-28 (UTC) · **Branch:** `feature/esp32-board-expansion` (all
changes kept **uncommitted**; no commit/push/merge, `main` untouched) ·
**Firmware:** 0.2.0-m1 · **Built target:** `c3-super-mini-sh1106-passive-buzzer`
only.

## 1. What was asked vs. what was done

| # | Requirement | Status | Where |
|---|---|---|---|
| 1 | Preserve OLED, face UI, menu, clock, touch | Done — no functional change; host tests confirm | display/face/menu/touch sources untouched this round |
| 2 | Keep GPIO7 as PWM/LEDC audio output | Done — `audioPin = 7` verified in the built ELF | profile JSON, generated header, ELF struct bytes |
| 3 | Clearly named new hardware profile | Done — `c3-super-mini-sh1106-passive-buzzer` (JSON + PlatformIO env + compile-time selection) | `config/profiles/c3-super-mini-sh1106-passive-buzzer.json`, `firmware/platformio.ini`, `firmware/src/os_config/hardware_profile.cpp` |
| 4 | Remove PAM8403-specific assumptions from the new profile | Done — profile contains no PAM8403 reference (enforced by a host-test assertion); its status text describes passive-buzzer direct drive | profile JSON; `tests/host/test_profiles.cpp` |
| 5 | Passive buzzer tone generation via PWM/LEDC | Done — same LEDC square-wave HAL drives the buzzer directly; no new driver needed | `firmware/src/hal/audio_pwm.cpp` |
| 6 | Buzzer silent when idle | Done — duty 0 written at begin/idle/tick-end/`silence()`; host tests assert the idle-silent state machine | `audio_pwm.cpp`, `tests/host/test_audio.cpp` |
| 7 | Non-blocking audio operations | Done — `startTone()`/`tick()` path used by UI, melodies and feedback (loop never stalls) | `firmware/src/main.cpp`, `sound_test_app.cpp` |
| 8 | Configurable volume/duty limits to protect GPIO and buzzer | Done — new optional profile field `audio.maxDutyPercent` (1–50, default 50 = historical behavior); buzzer profile uses **40**; on-duty = ceiling × volume/100 via `hal::pwmDutyFor()` (host-testable) | `scripts/gen_profiles_header.py`, `hardware_profile.h`, `audio_hal.h`, `audio_pwm.cpp`, `test_audio.cpp` |
| 9 | Preserve `beep <frequency>` and `volume` commands | Done — unchanged; work on any PWM profile; volume persists in NVS | `firmware/src/os_core/serial_cli.cpp` (untouched) |
| 10 | Sound Test plays short sequence of clearly distinguishable tones | Done — upgraded from 3 to 5 notes: C5–G5–C6–E6–G6 (523/784/1047/1319/1568 Hz, 120–160 ms each, 40 ms gaps, ≈0.8 s) | `firmware/src/apps/sound_test_app.cpp` |
| 11 | Touch feedback = short clean beep, no continuous buzz | Done — tap = 40 ms @ 1200 Hz, select/hold = 70 ms @ 1600 Hz, non-blocking, auto-silent | `firmware/src/main.cpp` (untouched, verified) |
| 12 | Audio init failure never blocks boot | Done — boot logs `[BOOT] audio: init-failed (continuing without audio)` and continues (unchanged, preserved) | `firmware/src/os_core/boot_sequence.cpp` |
| 13 | Don't change existing PAM8403 profile / other profiles | Done — all other profile JSONs byte-identical; PAM8403 keeps default ceiling 50 and device "amplifier" (identical tone math: `512×vol/100`), enforced by tests | `git diff` of `config/profiles/`, `test_profiles.cpp`, `test_audio.cpp` |
| 14 | Don't change unrelated functionality | Done — changes limited to: profile system, audio HAL comments/duty math, Sound Test sequence, tests, CI target lists, board docs | §2 below |

## 2. Exact change list

**New files (this round)**
- `config/profiles/c3-super-mini-sh1106-passive-buzzer.json` — profile: SH1106
  128×64 @0x3C, I2C GPIO4/5, TTP223 GPIO6, audio `{type: pwm, device:
  passive-buzzer, pin: 7, volume: 50, maxDutyPercent: 40}`; status honestly
  marked `SOFTWARE-VERIFIED ONLY`.
- `PASSIVE-BUZZER-WIRING.md` — wiring, buzzer requirements, electrical limits,
  flash offsets and the Sound Test / serial test procedure.
- `PASSIVE-BUZZER-BUILD-INFO.txt` — build metadata (delivered as
  `BUILD-INFO.txt`).

**Modified files**
- `firmware/platformio.ini` — added `[env:c3-super-mini-sh1106-passive-buzzer]`
  (esp32-c3-devkitm-1, 4 MB, `-DOS_PROFILE_C3_SUPER_MINI_SH1106_PASSIVE_BUZZER=1`).
  PAM8403 env untouched.
- `firmware/src/os_config/hardware_profile.cpp` — added the selection `#elif`
  for the new profile macro.
- `firmware/include/os_config/hardware_profile.h` — `HardwareProfile` gained
  `audioDevice` (informational load name) and `audioMaxDutyPercent` (protective
  duty ceiling).
- `firmware/include/hal/audio_hal.h` — documents both PWM loads (amplifier /
  passive buzzer); declares `hal::pwmDutyFor()`.
- `firmware/src/hal/audio_pwm.cpp` — duty computation moved into
  `pwmDutyFor(profile, volume)` = `(1024 × maxDutyPercent/100) × volume/100`;
  LEDC calls unchanged (`ledcAttach` @1000 Hz / 10-bit, `ledcWrite(duty)`,
  duty 0 on idle/stop). At the default ceiling 50 this reproduces the previous
  arithmetic exactly (`512 × volume/100`).
- `scripts/gen_profiles_header.py` — optional `audio.device` (validated:
  none/amplifier/passive-buzzer; pwm defaults to "amplifier", none-type to
  "none") and optional `audio.maxDutyPercent` (integer 1–50, default 50).
  Legacy profile JSONs remain valid unchanged.
- `firmware/include/os_config/hardware_profiles_gen.h` — regenerated (adds the
  new profile constant and the two new fields to every profile).
- `firmware/src/apps/sound_test_app.cpp` (+ header comment) — 5-note
  distinguishable test sequence; screen shows `audio: buzzer` /
  `audio: pwm` / `audio: none` depending on profile.
- `tests/host/test_profiles.cpp` — buzzer profile assertions (boardId, pins,
  audio type/pin/device/ceiling, no-PAM8403-text check, PAM8403 defaults
  preserved).
- `tests/host/test_audio.cpp` — `pwmDutyFor()` duty-limit tests for both
  profiles (0 at volume 0, 409/512 ceilings, monotonic 0–100 sweep) plus a
  buzzer-profile instance start/tick/silence state-machine test.
- `.github/workflows/build-firmware.yml`, `.github/workflows/firmware-ci.yml`
  — the new target added to the build matrix / compile-all list (profile ↔ env
  consistency is enforced by `verify_config.py`).
- `docs/BOARD-SUPPORT.md` — matrix row, wiring-defaults row and a "Passive
  buzzer audio output" section pointing to `PASSIVE-BUZZER-WIRING.md`, with the
  explicit warning that this profile is not hardware-verified.

## 3. Verification — software (all executed in this sandbox)

| Check | Command | Result |
|---|---|---|
| Config header regeneration | `python3 scripts/generate_config_headers.py` | OK (both headers regenerated) |
| Configuration validation | `python3 scripts/verify_config.py` | **ALL CHECKS PASSED** — brand schema, headers fresh, brand-literal scan clean, logo/theme registries, **10 profile/env targets consistent** |
| Host unit tests | `bash tests/host/run_host_tests.sh` | **560 passed, 0 failed** — includes the pre-existing suites (profiles, touch, audio, commands, menu, clock, game, settings, config) plus this round's buzzer profile & duty-limit assertions |
| Firmware build | `pio run -d firmware -e c3-super-mini-sh1106-passive-buzzer` | **SUCCESS**, exit 0, 146.64 s, **0 warnings** (RAM 16272/327680 = 5.0 %; flash 407212/1310720 = 31.1 %) |

**GPIO7 PWM/LEDC verification (binary evidence, not just config):**
- Generated header constant: `audioDevice "passive-buzzer"`, `audioPin 7`,
  `audioVolume 50`, `audioMaxDuty 40`.
- The profile constant is materialized in the ELF at `0x3c04ff78`
  (`.flash.rodata`); decoding its bytes shows `audioPin = 0x07`,
  `audioVolume = 0x32`, `audioMaxDuty = 0x28`, and the `audioDevice` pointer
  resolves to the string `"passive-buzzer"` at `0x3c040a94`.
- Disassembly: `AudioOutput::begin()` loads LEDC attach arguments
  (`li a1,1000` = 1000 Hz idle frequency, `li a2,10` = 10-bit resolution; pin
  taken from the profile struct) → `ledcAttach(GPIO7, 1000, 10)`; tone duty
  comes from `pwmDutyFor` (divu/mul/divu math in the binary).
- `firmware.map`: `src/hal/audio_pwm.cpp.o` resolves `ledcAttach` from
  `esp32-hal-ledc.c.o` — the audio path uses LEDC only.

**Idle silence / non-blocking verification:** host unit tests assert the full
`startTone → tick → auto-stop` state machine returns to silent (duty 0), that
rejected tones never activate, that `silence()` clears in-flight tones, and
that `pwmDutyFor(volume=0) = 0` — i.e. the firmware can never hold a non-zero
duty at idle. Boot, touch and select beeps ride this same path with 40–400 ms
windows.

**No I2S / external DAC dependency:** no `i2s`/`dac`/`analogWrite` call exists
in the audio HAL (only LEDC); the C3 has no DAC and none is referenced. The
pre-existing comment "ESP32-C3 has no DAC" is the only mention.

**Flash layout:** verified from this build tree — `bootloader@0x0000`,
`partitions@0x8000`, `boot_app0@0xe000`, `firmware@0x10000`; all four segments
byte-compared inside `firmware.factory.bin`.

## 4. Verification — physical hardware: **NONE (by design)**

Per the task restrictions no Wokwi/simulation was run and no physical hardware
was touched. The passive-buzzer path (audible output, loudness, resonance
behavior, wiring) is therefore **unverified on real hardware**. The profile
JSON itself carries `SOFTWARE-VERIFIED ONLY … NOT physically tested`, and
`docs/BOARD-SUPPORT.md` lists the profile as software-verified only.
`PASSIVE-BUZZER-WIRING.md` §7 is the owner's acceptance test.

Note on the PAM8403 profile: earlier owner hardware validation of the
PAM8403 board remains recorded in `config/profiles/
c3-super-mini-sh1106-pam8403.json` and applies to that profile only.

## 5. Incident note: PAM8403 build directory (transparent disclosure)

Adding the new environment changed `firmware/platformio.ini`, and PlatformIO's
config-checksum housekeeping then **removed the stale `.pio/build/
c3-super-mini-sh1106-pam8403` directory** during the new build (standard PIO
behavior; it cannot be disabled per-target). Nothing was lost: the delivered
PAM8403 artifacts (`download/OOFROBOT-MINI-OS-c3-super-mini-sh1106-pam8403/`)
were never touched, and both files were restored byte-for-byte into the build
tree, matching the previously recorded SHA256 values:
`firmware.bin = bff1431a…b5e1b09`, `firmware.elf = 222a4b6b…d788`. The PAM8403
profile JSON, its docs and its delivery folder are unchanged.

## 6. Deliverables

| File | Content |
|---|---|
| `firmware.bin` | application image, flash at **0x10000** |
| `firmware.elf` | ELF with symbols (debugging) |
| `firmware.factory.bin` | bonus: bootloader+partitions+boot_app0+app merged, flash at 0x0000 |
| `REPORT.md` | this report |
| `PASSIVE-BUZZER-WIRING.md` | wiring / requirements / safety / test guide |
| `BUILD-INFO.txt` | build metadata, offsets, evidence summary |
| `SHA256SUMS.txt` | checksums of all delivered files |
| `source-changes.patch` | complete uncommitted branch diff vs `origin/feature/esp32-board-expansion` (this round + the prior uncommitted QUBI work it builds on), incl. new files |
| `git-status.txt` | repo status snapshot |

## 7. How to use

1. Flash `firmware.bin` at `0x10000` (or `firmware.factory.bin` at `0x0000`).
2. Wire the passive buzzer per `PASSIVE-BUZZER-WIRING.md` §2 (GPIO7 → R1 100 Ω
   → buzzer(+); buzzer(−) → GND).
3. Acceptance test: serial `volume 0` → `beep 1000` (silent), `volume 30` →
   `beep 1000`, `volume 50` → `beep 2700` (resonance), then on-device boot
   beep, tap/hold beeps, and Sound Test 5-note sequence
   (`PASSIVE-BUZZER-WIRING.md` §7).
