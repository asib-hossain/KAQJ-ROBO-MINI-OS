# M1 Architecture — Brand-Independent Robot OS Foundation

**Status:** implemented on `feature/m1-brand-independent-os` (PR pending Owner review; nothing merged, nothing flashed).

## 1. Module separation (how branding stays out of the OS core)

The OS is split into four strictly separated layers. Brand text exists only
inside layer A; every other layer is machine-scanned to prove it is clean.

```
A. BRANDING MODULE (the only place brand/model text exists)
   config/brand.json                      single source of truth (7 fields)
   scripts/generate_config_headers.py     JSON -> C++ generator (dispatcher)
   scripts/gen_brand_header.py            brand.json  -> brand_config_gen.h
   scripts/gen_profiles_header.py         profiles    -> hardware_profiles_gen.h
   firmware/include/os_config/brand_config_gen.h   (GENERATED, do not edit)
   firmware/src/os_config/brand_config.cpp         (identity assembly)
   firmware/src/os_config/brand_logo_assets.cpp    (logo asset registry)
   firmware/include/os_assets/brand_logo_default.h (logo bitmap asset)
   firmware/src/ui/theme.cpp              HOME_SCREEN_THEME id registry

B. DEVICE IDENTITY MODULE
   firmware/include/os_config/device_identity.h
   firmware/src/os_config/device_identity.cpp   (pure, host-tested)
   firmware/src/os_config/device_id_esp.cpp     (MAC-derived device id)
   Adds the per-device identity (unique id, composed strings) on top of the
   branding module. A future persistent Robot Identity (NVS-backed) plugs in
   here WITHOUT touching OS core.

C. HARDWARE CONFIGURATION MODULE (brand-free)
   config/profiles/*.json                 human-editable profiles
   firmware/include/os_config/hardware_profiles_gen.h  (GENERATED)
   firmware/include/os_config/hardware_profile.h     (types + accessors)
   firmware/src/os_config/hardware_profile.cpp      (compile-time selection)
   Chip family, display driver, pins, touch, optional gyro, flash size.
   NO brand text - a future "ERA" model under another brand only adds a
   profile JSON.

D. OS CORE / HAL / UI / APPS (brand-free, scanned)
   firmware/src/main.cpp           shell: input routing, rendering, loop
   firmware/src/os_core/           boot sequence, menu, clock, CLI parser,
                                   settings, power, shell state
   firmware/src/hal/               DisplayHAL (SSD1306/SH1106), input HAL
   firmware/src/ui/                face engine, boot screen, menu, theme
   firmware/src/apps/              clock, game, settings
   All identity strings are read at runtime via device::instance() and
   brand::identity() - never written into source files.
```

**Enforcement.** `scripts/verify_config.py` runs six checks (automated):
schema validation of `brand.json`, generated-header freshness, a
**brand-literal scan** of every `.h/.cpp` under OS core/HAL/UI/apps/main
(0 occurrences of `BRAND_NAME`/`BRAND_SHORT_NAME`/`ROBOT_MODEL_NAME` is
required - only the generated headers are exempt), logo/theme registry
cross-checks against the JSON, and profile <-> platformio-environment matrix
consistency. The scan is also wired into the host test entry point
(`tests/host/run_host_tests.sh` regenerates + verifies before compiling).

## 2. Build system

PlatformIO + pioarduino platform (ESP-IDF 5.5.x libs / arduino-esp32 3.3.13
line, Adafruit_GFX 1.12.6 + Adafruit_BusIO 1.17.4 per the pinned M1
toolchain family). Library versions are pinned in `firmware/platformio.ini`.
Eight targets are configured across classic ESP32, ESP32-C3 (including the Super Mini board alias), and ESP32-S3. All targets compile from one source tree; only the compile-time hardware profile differs. A PlatformIO pre-build hook (`scripts/pio_gen_config.py`)
regenerates both headers from the JSON before every build.

## 3. Forward compatibility with the recorded future requirements

The recorded KAQJ ROBO OS requirements (F1-F8) are anticipated by design:
F1 (universal OS identity) is the composed `osName`; F2 (model selection
before flashing) maps to `config/profiles/`; F3 (persistent Robot Identity)
and F5/F8 (identity survives re-flash/OTA, version stored separately) plug
into `device::instance()` in a later milestone; F6/F7 (no silent model
change, authorized migration) are guarded by compile-time profile selection
- a model change is a deliberate build event.

Remaining limitations are listed honestly in `docs/LIMITATIONS.md`.
