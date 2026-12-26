# Rebranding Guide — changing brand and robot model

Everything identity-related is one JSON file:

```json
// config/brand.json
{
  "BRAND_NAME":        "KAQJ ROBO",     // boot screen, About, banner
  "BRAND_SHORT_NAME":  "KAQJ",
  "ROBOT_MODEL_NAME":  "QUBI",          // face/menu/footer model label
  "DEVICE_NAME":       "QUBI-01",       // home footer, About page
  "BRAND_LOGO":        "default",       // asset id in brand_logo_assets.cpp
  "BOOT_SCREEN_TEXT":  "KAQJ ROBO",
  "HOME_SCREEN_THEME": "classic-dark"   // theme id in ui/theme.cpp
}
```

## Rebrand procedure (no OS source is touched)

1. Edit `config/brand.json` (any subset of the 7 fields).
2. Rebuild (`pio run -d firmware -e <target>`). The PlatformIO pre-build
   hook regenerates `firmware/include/os_config/brand_config_gen.h` from
   the JSON automatically; `python3 scripts/generate_config_headers.py`
   does the same manually for IDE users.
3. (Optional) new logo: drop a 1-bit bitmap header into
   `firmware/include/os_assets/`, register one row in
   `firmware/src/os_config/brand_logo_assets.cpp`, set `BRAND_LOGO` to its id.
4. (Optional) new theme: one row in `firmware/src/ui/theme.cpp`.
5. `python3 scripts/verify_config.py` proves the architecture constraint
   still holds (brand-literal scan + registries + matrix).

## Adding a robot model (possibly under a different brand)

1. Add `config/profiles/<board-id>.json` (chip, display, pins, touch,
   optional gyro, flash size, validation-status strings).
2. Add one `[env:<board-id>]` block in `firmware/platformio.ini` with the
   matching `-DOS_PROFILE_***=1` flag.
3. Rebuild that target. The OS core, HAL, navigation, apps and drivers are
   untouched in both cases - enforced by the automated scan, not by policy.

## Does changing branding require recompilation?

**Yes - one rebuild, zero source edits.** The firmware is a single offline
binary; identity defaults are compiled in from the generated header (no
cloud, no internet, deterministic flashing). The rebuild is fully automated
by the pre-build hook, so "recompile" means: edit JSON -> `pio run`.

Runtime-mutable branding (NVS-backed identity overrides) is deliberately
**not** part of M1: the recorded future requirements (F3/F5/F8) need
identity that survives re-flashing and OTA, which requires the flash-layout
+ OTA milestones first. The injection point is `device::instance()`
(see `docs/ARCHITECTURE.md` layer B).
