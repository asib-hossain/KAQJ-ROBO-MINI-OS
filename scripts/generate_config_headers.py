#!/usr/bin/env python3
"""
generate_config_headers.py — Device Identity & Branding Configuration generator.

Reads:
  config/brand.json            (BRAND_NAME, BRAND_SHORT_NAME, ROBOT_MODEL_NAME,
                                DEVICE_NAME, BRAND_LOGO, BOOT_SCREEN_TEXT,
                                HOME_SCREEN_THEME)
  config/profiles/*.json       (hardware profiles: chip, display, pins, touch, gyro)

Writes (GENERATED — never hand-edited):
  firmware/include/os_config/brand_config_gen.h
  firmware/include/os_config/hardware_profiles_gen.h

The OS core, HAL, navigation, apps and drivers NEVER contain brand literals;
they consume the generated `brand::` constants through device_identity.h.

Usage:
  python3 scripts/generate_config_headers.py            # regenerate
  python3 scripts/generate_config_headers.py --check    # exit 1 if out of date
"""

import json
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
CONFIG_DIR = REPO_ROOT / "config"
PROFILES_DIR = CONFIG_DIR / "profiles"
OUT_DIR = REPO_ROOT / "firmware" / "include" / "os_config"

BRAND_FIELDS = [
    "BRAND_NAME",
    "BRAND_SHORT_NAME",
    "ROBOT_MODEL_NAME",
    "DEVICE_NAME",
    "BRAND_LOGO",
    "BOOT_SCREEN_TEXT",
    "HOME_SCREEN_THEME",
]

VALID_CHIPS = {"esp32-c3": "ChipFamily::ESP32_C3", "esp32-s3": "ChipFamily::ESP32_S3"}
VALID_DISPLAYS = {"ssd1306": "DisplayDriver::SSD1306", "sh1106": "DisplayDriver::SH1106"}
VALID_TOUCH = {"none": "TouchType::NONE", "digital": "TouchType::DIGITAL"}

GENERATED_BANNER = """// ============================================================
// GENERATED FILE — DO NOT EDIT BY HAND.
// Source of truth: {source}
// Regenerate with: python3 scripts/generate_config_headers.py
// (The PlatformIO pre-build script re-runs this automatically.)
// ============================================================
#pragma once
"""

ERR_PREFIX = "verify_config: ERROR"


def fail(msg: str) -> None:
    print(f"{ERR_PREFIX}: {msg}", file=sys.stderr)
    sys.exit(1)


def esc(s: str) -> str:
    """Escape a string for a C++ string literal."""
    out = s.replace("\\", "\\\\").replace('"', '\\"')
    if any(ord(c) > 126 or ord(c) < 32 for c in out):
        fail(f"non-ASCII/control characters in config value: {s!r}")
    return out


def load_brand() -> dict:
    path = CONFIG_DIR / "brand.json"
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        fail(f"cannot read {path}: {e}")
    missing = [f for f in BRAND_FIELDS if f not in data]
    if missing:
        fail(f"brand.json missing required fields: {', '.join(missing)}")
    extra_allowed = {"_comment"}
    unknown = [k for k in data if k not in BRAND_FIELDS and k not in extra_allowed]
    if unknown:
        fail(f"brand.json has unknown fields: {', '.join(unknown)}")
    for f in BRAND_FIELDS:
        if not isinstance(data[f], str) or not data[f].strip():
            fail(f"brand.json field {f} must be a non-empty string")
    return {f: data[f] for f in BRAND_FIELDS}


def gen_brand_header(brand: dict) -> str:
    lines = [GENERATED_BANNER.format(source="config/brand.json")]
    lines.append("#include <stdint.h>\n")
    lines.append("// Device Identity and Branding Configuration (compile-time defaults).")
    lines.append("// All OS modules read these through device_identity.h — never hardcode")
    lines.append("// brand or model names in OS core, HAL, apps or drivers.\n")
    lines.append("namespace brand {\n")
    lines.append("// OS name is composed from the brand name only (never hardcoded elsewhere).")
    lines.append("inline constexpr const char* BRAND_NAME        = \"%s\";" % esc(brand["BRAND_NAME"]))
    lines.append("inline constexpr const char* BRAND_SHORT_NAME  = \"%s\";" % esc(brand["BRAND_SHORT_NAME"]))
    lines.append("inline constexpr const char* ROBOT_MODEL_NAME  = \"%s\";" % esc(brand["ROBOT_MODEL_NAME"]))
    lines.append("inline constexpr const char* DEVICE_NAME       = \"%s\";" % esc(brand["DEVICE_NAME"]))
    lines.append("inline constexpr const char* BRAND_LOGO_ASSET  = \"%s\";  // asset id in brand_logo_assets.cpp registry" % esc(brand["BRAND_LOGO"]))
    lines.append("inline constexpr const char* BOOT_SCREEN_TEXT  = \"%s\";" % esc(brand["BOOT_SCREEN_TEXT"]))
    lines.append("inline constexpr const char* HOME_SCREEN_THEME = \"%s\";  // theme id resolved by ui/theme" % esc(brand["HOME_SCREEN_THEME"]))
    lines.append("}  // namespace brand\n")
    return "\n".join(lines)


def parse_i2c_addr(s: str) -> int:
    try:
        return int(s, 16) if s.lower().startswith("0x") else int(s)
    except ValueError:
        fail(f"invalid I2C address: {s!r}")


def load_profile(path: Path) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        fail(f"cannot read {path}: {e}")
    for key in ("boardId", "chip", "flashBytes", "display", "i2c", "touch", "gyro", "status"):
        if key not in data:
            fail(f"{path.name}: missing field '{key}'")
    if data["chip"] not in VALID_CHIPS:
        fail(f"{path.name}: unsupported chip '{data['chip']}'")
    if data["display"]["driver"] not in VALID_DISPLAYS:
        fail(f"{path.name}: unsupported display driver '{data['display']['driver']}'")
    if data["touch"]["type"] not in VALID_TOUCH:
        fail(f"{path.name}: unsupported touch type '{data['touch']['type']}'")
    addr = parse_i2c_addr(data["display"]["i2cAddress"])
    if not 0x08 <= addr <= 0x77:
        fail(f"{path.name}: display I2C address {addr:#x} out of range")
    # Sanity: C3 safe GPIO range 0..21 (flash pins 11..17 reserved), S3 0..21 + 26..48
    pins = [data["i2c"]["sda"], data["i2c"]["scl"], data["touch"]["pin"]]
    for p in pins:
        if p != -1 and not (0 <= p <= 48):
            fail(f"{path.name}: GPIO {p} out of range")
    if data["chip"] == "esp32-c3":
        for p in pins:
            if 11 <= p <= 17:
                fail(f"{path.name}: GPIO {p} is reserved for internal flash on ESP32-C3")
    return data


def symbol_for(board_id: str) -> str:
    return "PROFILE_" + board_id.upper().replace("-", "_")


def gen_profiles_header(profiles: list) -> str:
    lines = [GENERATED_BANNER.format(source="config/profiles/*.json")]
    lines.append("#include <stdint.h>")
    lines.append('#include "os_config/hardware_profile.h"\n')
    lines.append("// Hardware profiles — one compile-time constant per board target.")
    lines.append("// Selected per build via OS_PROFILE_* macros in firmware/platformio.ini.")
    lines.append("// Hardware configuration is deliberately separate from brand identity.")
    lines.append("namespace hw {\nnamespace profiles {\n")
    for p in profiles:
        sym = symbol_for(p["boardId"])
        disp = p["display"]
        gyro = p["gyro"]
        touch = p["touch"]
        lines.append(f"// boardId: {p['boardId']}")
        lines.append(f"// pins status:      {p['status']['pins']}")
        lines.append(f"// hw validation:    {p['status']['hardwareValidation']}")
        lines.append(f"static constexpr HardwareProfile {sym} = {{")
        lines.append(f'  /* boardId       */ "{esc(p["boardId"])}",')
        lines.append(f'  /* chip          */ {VALID_CHIPS[p["chip"]]},')
        lines.append(f'  /* chipName      */ "{esc(p["chip"].upper().replace("ESP32-", "ESP32-"))}