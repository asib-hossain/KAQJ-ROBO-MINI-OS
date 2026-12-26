#!/usr/bin/env python3
"""gen_brand_header.py — writes brand_config_gen.h from config/brand.json.

The 7 identity fields (BRAND_NAME, BRAND_SHORT_NAME, ROBOT_MODEL_NAME,
DEVICE_NAME, BRAND_LOGO, BOOT_SCREEN_TEXT, HOME_SCREEN_THEME) are the
compile-time defaults; OS modules consume them via device_identity.h.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_common import BANNER, CONFIG_DIR, OUT_DIR, check_out, esc, fail, write_out  # noqa: E402

BRAND_FIELDS = ["BRAND_NAME", "BRAND_SHORT_NAME", "ROBOT_MODEL_NAME",
                "DEVICE_NAME", "BRAND_LOGO", "BOOT_SCREEN_TEXT", "HOME_SCREEN_THEME"]


def load_brand():
    path = CONFIG_DIR / "brand.json"
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        fail(f"cannot read {path}: {e}")
    missing = [f for f in BRAND_FIELDS if f not in data]
    if missing:
        fail(f"brand.json missing required fields: {', '.join(missing)}")
    extra = {"_comment"}
    unknown = [k for k in data if k not in BRAND_FIELDS and k not in extra]
    if unknown:
        fail(f"brand.json has unknown fields: {', '.join(unknown)}")
    for f in BRAND_FIELDS:
        if not isinstance(data[f], str) or not data[f].strip():
            fail(f"brand.json field {f} must be a non-empty string")
    return {f: data[f] for f in BRAND_FIELDS}


def gen_brand_header(b):
    L = [BANNER.format(source="config/brand.json"), "#include <stdint.h>\n"]
    L.append("// Device Identity and Branding Configuration (compile-time defaults).")
    L.append("// All OS modules read these through device_identity.h - never hardcode")
    L.append("// brand or model names in OS core, HAL, apps or drivers.\n")
    L.append("namespace brand {\n")
    L.append("// OS name is composed from the brand name only (never hardcoded elsewhere).")
    for f, cmt in [("BRAND_NAME", None), ("BRAND_SHORT_NAME", None),
                   ("ROBOT_MODEL_NAME", None), ("DEVICE_NAME", None),
                   ("BRAND_LOGO", "  // asset id in brand_logo_assets.cpp registry"),
                   ("BOOT_SCREEN_TEXT", None),
                   ("HOME_SCREEN_THEME", "  // theme id resolved by ui/theme")]:
        pad = " " * (14 + max(0, 23 - len(f)))
        L.append(f'inline constexpr const char* {f}{pad}= "{esc(b[f])}";{cmt or ""}')
    L.append("}  // namespace brand\n")
    return "\n".join(L)


def main():
    check = "--check" in sys.argv
    header = gen_brand_header(load_brand())
    out = OUT_DIR / "brand_config_gen.h"
    if check:
        check_out(out, header)
    else:
        write_out(out, header)


if __name__ == "__main__":
    main()
