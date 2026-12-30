# OOFROBOT Era OS 0.6.4 — Two Targeted Fixes Only

**Date:** 2026-12-29
**Branch:** `feature/esp32-board-expansion` (working copy only — nothing
committed, pushed, merged or deployed; `main` untouched)
**Base version:** 0.6.3 → **New firmware version:** **0.6.4**
**Scope honored:** only the two authorized fixes were implemented. Games,
settings, timer, touch controls, Wi-Fi, website integration, display
configuration, GPIO assignments, the single-face-engine architecture, all 25
approved Dasai Mochi expressions and all 1,336 original frames are unchanged.

---

## Fix 1 — the two duplicate face entries removed from the device UI

### What the two entries actually were (identified from the source, not guessed)

The device has exactly one navigation list (the vertical main menu). It
contained **two face-related rows**:

| Removed row | Menu position | What it did |
|---|---|---|
| **"Face"** (`MenuItem::FACE`) | first row | re-entered the animated home face (exit-menu row) |
| **"Faces"** (`MenuItem::FACES`) | **immediately under "Settings"** in the visible list | opened the on-device expression selector app (`FacesApp`, slot 7) |

These are the only two face-related entries anywhere in the on-device UI, and
they duplicate one function: showing/choosing the face. "Faces" appears
directly under "Settings" while scrolling — i.e. in the Settings section of
the list — which is what made the duplication visible.

### What was removed

- `MenuItem::FACE` and `MenuItem::FACES` deleted from the menu model
  (`menu_model.h/.cpp`). The menu is now exactly: **Clock, Games, Timer,
  Sound Test, Settings, Website** (6 rows, labels verified by host tests).
- The on-device selector app is removed with its row — it existed only
  behind that menu entry and became unreachable:
  - `era/include/apps/faces_app.h` + `era/src/apps/faces_app.cpp` deleted;
  - `AppSlots.faces` + registry slot 7 removed (`app_registry.*`, appCount 8→7);
  - `shell.facesApp` member and its `openApp(7)` branch removed
    (`shell.h`, `main.cpp`);
  - `ShellFacePackActions` (the app's save adapter) removed
    (`boot_sequence.cpp`).
- All related menu handling and host-test coverage for the two rows updated
  (`test_menu.cpp` rewritten for 6 entries; FacesApp sections retired in
  `test_facepack.cpp`, `test_face_062.cpp`, `test_single_engine.cpp`,
  `test_mood.cpp` — replaced with pack-layer equivalents that keep the same
  guarantees).

### What was NOT removed (preservation requirements)

- **The main Dasai Mochi face engine — untouched.** `facepack/` (mood engine,
  player, supervisor, all 25 expressions, all 1,336 frames) has zero
  functional changes; only stale comments that mentioned the removed app were
  corrected.
- **The Faces functionality still exists in its separate, proper locations:**
  - the **home screen itself** boots straight into the animated face;
  - **touch reactions** pick a random expression per contact (unchanged);
  - the **website** still selects the resting expression
    (`facePack.index`, validated against the exact 25-expression wire list);
  - the **serial CLI** still accepts every legacy emotion word and maps it to
    an approved expression (bounded, watchdog-protected previews).
  The removed pieces were only the duplicate *menu rows* and the
  *duplicate on-device picker screen*.

### The one required navigation adjustment (documented, not silent)

"Face" was also the **only route from the menu back to the home face**.
Deleting both rows without replacing that route would trap the robot in the
menu. The minimal fix reuses the **existing** gesture vocabulary — no new
screen, no new hardware, no redesign:

| Screen | Gesture | Action |
|---|---|---|
| Home face | PRESS / TAP | one random Mochi reaction (unchanged) |
| Home face | HOLD (600 ms, while pressed) | open menu (unchanged) |
| Menu | TAP | next item (unchanged) |
| Menu | MEDIUM_HOLD (release 600–1200 ms) | select/open item (was HOLD) |
| Menu | **LONG_HOLD (release ≥ 1200 ms)** | **back to the home face (new — replaces the removed "Face" row)** |
| App | LONG_HOLD | back to menu (unchanged) |

The menu now uses the same release-classified gesture language as app
screens (`setPatternMode` covers APP and MENU), the hold-progress bar fills
toward the 1200 ms mark with the 600 ms notch like app screens, and the
gesture ladder is uniform: TAP = advance, MEDIUM_HOLD = select/adjust,
LONG_HOLD = back (APP → MENU → FACE).

---

## Fix 2 — passive buzzer: root cause and fix

### Root cause (identified from source + the delivered 0.6.3 ELF, verified against Arduino Core 3.3.13 / ESP-IDF 5.5 sources)

The firmware's LEDC API usage was *formally correct* Core 3.x code
(`ledcAttach` at boot, then `ledcChangeFrequency()` + `ledcWrite()` per tone —
confirmed by disassembling the delivered 0.6.3 `firmware.elf`), and ESP-IDF
5.5's `ledc_timer_config()` does not clear channel duty. The reason the
buzzer produced no audible sound is the **drive depth chain**, which collapsed
to ~20 % duty depth and then lost several more dB:

1. **Duty ceiling 40 %** in `config/profiles/c3-super-mini-sh1106-passive-buzzer.json`
   (`audio.maxDutyPercent = 40`), applied on top of…
2. **Default volume 50 %** — and the documented "volume comes from the
   profile's `audio.volume`" rule was **never implemented**:
   `defaultSettings()` hardcoded 50, so the profile value was dead.
   Effective on-duty = 1024 × 40 % × 50 % = **204/1024 ≈ 20 %**.
3. A 20 %-duty square wave carries roughly a quarter of the energy of the
   symmetric 50 % square wave that Espressif's own `ledcWriteTone()` drives
   (0x1FF). Through the recommended 100 Ω series resistor and at the OS's
   test/feedback tones (1–1.6 kHz, below a typical passive buzzer's 2–4 kHz
   resonance), the result on hardware is **effectively silent** — matching the
   "the passive buzzer is not producing sound" report. (Note: *tones had never
   been physically verified* on any earlier build — 0.6.2/0.6.3 hardware tests
   covered boot/display/touch/audio *init* only.)

### Fixes applied (all non-blocking; idle stays duty 0 = true silence)

| # | Fix | File(s) |
|---|---|---|
| 1 | Tones start with the **canonical Core 3.x `ledcWriteTone(pin, hz)`** (timer reconfig + 50 % symmetric drive in one IDF-verified call; return value checked — 0 = failure → `startTone` reports failure instead of playing nothing); volume is then a **duty-depth correction** via `ledcWrite(pin, duty)` | `era/src/hal/audio_pwm.cpp`, `era/include/hal/audio_hal.h` |
| 2 | `pwmDutyFor()` ceiling **clamped to 50 %** (the symmetric wave — the physical maximum for a single-ended 0–3.3 V GPIO drive); documented honestly | `audio_pwm.cpp` |
| 3 | Passive-buzzer profile: `maxDutyPercent` 40 → **50**, `volume` 50 → **100** (full symmetric drive on first boot) | `config/profiles/c3-super-mini-sh1106-passive-buzzer.json` (+ regenerated `hardware_profiles_gen.h`) |
| 4 | `defaultSettings()` now **actually reads the profile's `audio.volume`** (what `BOOT-AND-SERIAL-CONTRACT.md` always documented). Buzzer build boots at volume 100 → duty 512/1024; devices with a saved volume keep it | `era/src/os_core/settings_store.cpp` |
| 5 | Diagnostics: boot log now prints the effective duty depth — `[BOOT] audio: pwm ready on GPIO7 (volume 100%, duty 512/1024)` at init and `[BOOT] audio: volume <n>% (duty <n>/1024)` after settings apply — so a silent-buzzer test is diagnosable from serial alone | `era/src/os_core/boot_sequence.cpp`, contract doc |

**Stop behavior is unchanged and verified:** every path (`tone()`, `tick()`,
`silence()`, Sound Test end-of-melody) writes duty 0 — the pin idles LOW; a
continuous buzz remains impossible by construction.

**Software verification:** host tests assert `pwmDutyFor` for both profiles
(volume 0 → 0, 50 → 256, 100 → 512), monotonicity, the ceiling clamp, the
state machine (start → active → auto-silent), plus the same two long
randomized audio-adjacent simulations as 0.6.3. **The buzzer's physical
loudness is software-verifiable only up to the duty math — the audible
outcome requires the physical test in `HARDWARE-TESTING.md`.**

---

## Files changed (complete list)

| File | Change |
|---|---|
| `era/include/os_core/menu_model.h` | menu = 6 items; FACE/FACES removed |
| `era/src/os_core/menu_model.cpp` | labels for the two rows removed |
| `era/src/main.cpp` | menu pattern-mode gestures; LONG_HOLD = face; FACE/FACES cases + `openApp(7)` removed; hold-bar semantics |
| `era/include/os_core/shell.h` | `facesApp` member removed |
| `era/src/os_core/boot_sequence.cpp` | selector binding + adapter removed; duty-depth boot logs |
| `era/include/apps/app_registry.h`, `era/src/apps/app_registry.cpp` | slot 7 removed, appCount 7 |
| `era/include/apps/faces_app.h`, `era/src/apps/faces_app.cpp` | **deleted** (unreachable app) |
| `era/src/hal/audio_pwm.cpp` | `ledcWriteTone` start + duty correction; ceiling clamp |
| `era/include/hal/audio_hal.h` | tone-path contract comment |
| `era/src/os_core/settings_store.cpp` | factory volume from profile |
| `era/include/os_core/os_constants.h` | version 0.6.4 + change record |
| `config/profiles/c3-super-mini-sh1106-passive-buzzer.json` | volume 100, maxDutyPercent 50, status text |
| `era/include/os_config/hardware_profiles_gen.h` | regenerated from the profile JSON |
| `docs/BOOT-AND-SERIAL-CONTRACT.md` | 6-row menu, gesture table, audio anchors |
| `PASSIVE-BUZZER-WIRING.md` | 0.6.4 drive section, test sequence, diagnostics |
| `tests/host/test_menu.cpp` | rewritten for the 6-entry menu |
| `tests/host/test_facepack.cpp`, `test_face_062.cpp`, `test_single_engine.cpp`, `test_mood.cpp` | FacesApp sections retired with the app; pack-layer equivalents added |
| `tests/host/test_audio.cpp` | new duty expectations (buzzer 50 % ceiling, volume 100) |
| `tests/host/test_profiles.cpp` | buzzer profile volume/ceiling/status assertions |
| `tests/host/test_settings.cpp` | profile-driven default-volume assertion |
| `tests/host/run_host_tests.sh` | `faces_app.cpp` removed from the build list |
| `era/include/facepack/dasai_mochi.h`, `era/src/facepack/dasai_mochi.cpp`, `era/include/facepack/mood_engine.h` | stale comments only (no functional change) |

Working-copy restoration (required for any build, not a functional change):
the sandbox recycle resurrected the 7 old-Era-engine files + 3 retired test
files that Era 0.6.3 had deleted (they cannot compile against 0.6.3 headers);
they were removed again so the tree is byte-identical to the delivered 0.6.3
state before the two fixes.

## Verification results

- **Host test suite: 18,059,869 checks passed, 0 failed** — includes the
  25-expression/1,336-frame decode proofs, the 2-hour randomized touch
  integration (368 reactions, 0 failed starts, all returned to Default) and
  the 24-hour single-engine simulation (2,837 touches, 2,266 serial previews,
  0 stuck, 0 invalid).
- **Builds: all 7 environments compile.** Target
  `c3-super-mini-sh1106-passive-buzzer`: RAM 43,500/327,680 (13.3 %), Flash
  1,479,389 bytes (75.2 % of the 1,875 KB app partition) — 632 bytes smaller
  than 0.6.3 (the removed selector app). Also verified: `c3-ssd1306`,
  `c3-sh1106`, `c3-super-mini-ssd1306`, `c3-super-mini-sh1106`,
  `c3-super-mini-sh1106-pam8403`, `esp32-devkit-v1-sh1106`.
- **Warnings:** 0 in all touched code. 2 pre-existing warnings remain in
  files byte-identical to 0.6.3 (untouched per the two-fix-only constraint):
  `era_web.cpp:178` unused variable `version`; `wifi_link.cpp:296` `%d` vs
  `long int` format.
- **On-device menu strings:** `Face` / `Faces` no longer exist in the
  firmware image (verified by binary string scan below).

## Firmware downloads

See `SHA256SUMS.txt` for checksums of every artifact.

| Artifact | Path |
|---|---|
| App image (flash at 0x10000) | `firmware/c3-super-mini-sh1106-passive-buzzer/firmware.bin` |
| Factory image (flash at 0x0000) | `firmware/c3-super-mini-sh1106-passive-buzzer/firmware.factory.bin` |
| Bootloader / partitions / boot_app0 / flash_args | same folder |
| ELF (debug/analysis) | `firmware/c3-super-mini-sh1106-passive-buzzer/firmware.elf` |

## Requires physical hardware testing

Nothing in this delivery can confirm the buzzer's *audible* output. The
complete checklist is in `HARDWARE-TESTING.md`; the short version:

1. Flash `firmware.factory.bin` @ 0x0000 (or `firmware.bin` @ 0x10000).
2. Serial: confirm `[BOOT] audio: pwm ready on GPIO7 (volume 100%, duty
   512/1024)` and `[BOOT] audio: volume 100% (duty 512/1024)`.
3. `volume 0` → `beep 1000` must be silent (wiring-safe check).
4. `volume 100` → `beep 2700` (resonance), `beep 1000`, boot beep, touch
   beeps, timer alert, Sound Test melody.
5. If still fully silent: scope GPIO7 for the 3.3 V square wave, then check
   wiring/polarity/buzzer type per the checklist. A scope-confirmed square
   wave with silence = hardware (wiring/buzzer), not firmware.
6. A device upgraded over an existing install keeps its saved NVS volume —
   run `volume 100` once (serial) or Settings → Volume if it was lowered.
