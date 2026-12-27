# M1 Verification — build results, tests, honest status

**Branch:** `feature/m1-brand-independent-os` (from `main` @ `3a991ac`)
**Convention:** observed PASS / FAIL / BLOCKED only. No hardware flashed,
nothing merged, nothing deployed from this branch.

## 1. What was implemented

| Area | Status |
|---|---|
| Branding / device-identity / hardware / OS module separation | IMPLEMENTED + automated verification |
| ESP32-C3 + ESP32-S3 (4 board targets) | 4/4 compile-verified |
| SSD1306 + SH1106 display HAL | SSD1306 = simulation-verified lineage; SH1106 = compile-verified / hardware-pending |
| Boot & hardware detection (8-step, degraded path) | IMPLEMENTED (runtime proof pending simulation) |
| Animated home face (existing engine preserved) | PORTED verbatim from tests 005/006 |
| Vertical main menu | IMPLEMENTED (+ host tests) |
| Touch + optional gyro navigation | IMPLEMENTED (gyro optional, profile-gated) |
| Settings (contrast / sleep timeout / auto emotions / About) | IMPLEMENTED, NVS-persisted |
| Clock (offline, serial-synced) | IMPLEMENTED (+ host tests) |
| Basic game ("Jump") | IMPLEMENTED (+ host tests) |
| Sleep & wake (soft sleep) | IMPLEMENTED |
| Existing 9-emotion + 7-action serial functionality | PRESERVED verbatim |

## 2. Hardware build results (observed)

Toolchain: PlatformIO 6.2.0, pioarduino `platform-espressif32` 55.03.313
(ESP-IDF 5.5.x libs, arduino-esp32 **3.3.13** - same 3.3.x family as the
pinned M1 toolchain 3.3.12), Adafruit_GFX 1.12.6, Adafruit_BusIO 1.17.4,
Adafruit_SSD1306 2.5.9.

All four board targets compile clean from one source tree (exit 0, no
warnings): `pio run -d firmware -e <target>`

| Target | Chip / Flash | Display | RAM used | Flash used | Result |
|---|---|---|---|---|---|
| `c3-ssd1306` | C3 / 4 MB | SSD1306 | 16,104 B (4.9%) | 390,416 B (29.8% of 1.25 MB app) | **SUCCESS** |
| `c3-sh1106` | C3 / 4 MB | SH1106 | 16,104 B (4.9%) | 390,416 B (29.8%) | **SUCCESS** |
| `s3-ssd1306` | S3 / 8 MB | SSD1306 | 24,724 B (7.5%) | 387,676 B (11.6% of 3.25 MB app) | **SUCCESS** |
| `s3-sh1106` | S3 / 8 MB | SH1106 | 24,724 B (7.5%) | 387,644 B (11.6%) | **SUCCESS** |

Partition layout: default single-app table (M1 build-test configuration,
as documented). Dual-OTA partition work stays with the approved M2 plan.

**No physical hardware was flashed or validated.** Physical bring-up
(HW-0..HW-8) remains behind the separate Owner hardware gate.

## 3. Test results (observed)

**Existing tests (preservation):** `tests/test-005-*` and `tests/test-006-*`
are byte-identical to baseline `3a991ac`; the PR diff touches them in zero
lines. The emotion/action functionality they verify is preserved inside the
OS by the verbatim Face Engine port and the verbatim serial contract.

**Host unit tests (new) - PASS:** `bash tests/host/run_host_tests.sh` ->
**186 passed, 0 failed** (g++ 14.2.0, `-std=gnu++17 -Wall -Wextra
-Werror`). Coverage: branding chain (generated defaults, composed identity,
logo registry, MAC device id), hardware profiles (all four profiles, S3
PROVISIONAL marker, C3 SIMULATION marker), theme resolution + fallback,
menu model (order/wrap/labels), clock model (civil conversion incl. leap
day, formatting, drift, build-time parsing), command parser (9 emotions,
7 actions, additive OS commands, normalization, unknown handling), game
logic (reset/idle/game-over/scoring/jump/respawn), settings (defaults,
timeout mapping, store roundtrip).

**Architecture verification - PASS:** `python3 scripts/verify_config.py` ->
ALL CHECKS PASSED: brand.json schema (7 fields), generated headers fresh,
brand-literal scan of OS core/HAL/UI/apps/main (0 hits), logo + theme
registry cross-checks, profile <-> platformio env matrix (4/4).

**Simulation (Wokwi) - PENDING OWNER RUN:** harness provided
(`simulation/c3-ssd1306/`: `wokwi.toml`, `diagram.json` with SSD1306 +
TTP223, `diagram-degraded.json` for the no-display path). Anchors are
pre-registered in `docs/BOOT-AND-SERIAL-CONTRACT.md`.

## 4. Commit structure (feature branch, no direct main commits)

**Disclosure:** the first push attempt was interrupted mid-call, leaving
one partial commit (`3c790ab`) with a stray `IGNORE-ME-1` file and a
corrupted `config/profiles/c3-sh1106.json`. The following commits remove /
repair both and complete the implementation; the final branch tree was
verified against the locally tested tree before the PR was opened.

Exact SHAs are listed in the PR description.

## 5. Repository hygiene

- No commits to `main`; nothing merged; nothing deployed.
- Website (`KAQJ-ROBO` repository) and any production database untouched.
- No cloud or internet dependency introduced: the firmware is fully offline
  (no NTP, no OTA, no telemetry; settings persist to local NVS only).
- Existing tests preserved byte-identical.

## 6. How to verify this PR locally

```bash
python3 scripts/verify_config.py        # architecture checks
bash tests/host/run_host_tests.sh       # 186 host tests
cd firmware && pio run                  # default target c3-ssd1306
pio run -e c3-sh1106 -e s3-ssd1306 -e s3-sh1106
```

Optional simulation (Owner): build `c3-ssd1306`, then open
`simulation/c3-ssd1306/diagram.json` in Wokwi.


## 7. Branding update after the original M1 verification

The original build and host-test results above were recorded before the official
OOFROBOT branding update. The following files have since been updated on the
feature branch:

- `config/brand.json`: official brand and short name are now `OOFROBOT`;
  robot model remains `QUBI`.
- `firmware/include/os_config/brand_config_gen.h`: regenerated defaults
  reflect `OOFROBOT`.
- `README.md` and `docs/REBRANDING-GUIDE.md`: current public-facing brand
  references now use `OOFROBOT`.

**Post-update validation is pending.** Re-run
`python3 scripts/verify_config.py`, all 186 host tests, and all four
PlatformIO targets against the updated branch before treating the original
results as current. No physical hardware or Wokwi validation is claimed here.
