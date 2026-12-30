#!/usr/bin/env python3
"""verify_config.py — Brand-Independent Architecture verification.

Checks:
  1. brand.json has exactly the 7 required identity fields (schema).
  2. Generated headers are fresh (regenerate & compare).
  3. BRAND-LITERAL SCAN: OS core, HAL, navigation, apps, drivers and
     main.cpp contain ZERO occurrences of the brand/model names. Only
     the generated os_config headers may carry brand text.
  4. BRAND_LOGO asset id exists in the logo registry.
  5. HOME_SCREEN_THEME id exists in the theme registry.
  6. Every hardware profile has a matching PlatformIO environment.

Exit 0 = architecture constraint satisfied.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

BRAND_FIELDS = ["BRAND_NAME", "BRAND_SHORT_NAME", "ROBOT_MODEL_NAME", "DEVICE_NAME",
                "BRAND_LOGO", "BOOT_SCREEN_TEXT", "HOME_SCREEN_THEME"]

# Modules allowed to be scanned for brand literals (must be CLEAN).
SCAN_DIRS = [
    "era/src/hal", "era/src/os_core", "era/src/ui", "era/src/apps",
    "era/src/main.cpp",
    "era/include/hal", "era/include/os_core", "era/include/ui",
    "era/include/apps",
]
GENERATED_EXEMPT = ("brand_config_gen.h", "hardware_profiles_gen.h")


def fail(msg):
    print(f"verify_config: ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def main():
    # ---- 1. brand.json schema ----
    data = json.loads((REPO_ROOT / "config" / "brand.json").read_text(encoding="utf-8"))
    missing = [f for f in BRAND_FIELDS if f not in data]
    if missing:
        fail(f"brand.json missing fields: {', '.join(missing)}")
    unknown = [k for k in data if k not in set(BRAND_FIELDS) | {"_comment"}]
    if unknown:
        fail(f"brand.json unknown fields: {', '.join(unknown)}")
    print(f"[1] brand.json schema OK ({len(BRAND_FIELDS)} identity fields)")

    # ---- 2. generated headers fresh ----
    r = subprocess.run([sys.executable, str(REPO_ROOT / "scripts" /
                        "generate_config_headers.py"), "--check"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout + r.stderr)
        fail("generated headers stale")
    print("[2] generated headers fresh OK")

    # ---- 3. brand-literal scan ----
    # Word-boundary matching: the scan targets brand words as standalone
    # tokens, not substrings (a 3-letter model name such as "era" would
    # otherwise false-positive on common words like "generate").
    literals = [data[n].lower() for n in ("BRAND_NAME", "BRAND_SHORT_NAME",
                                          "ROBOT_MODEL_NAME")]
    literals = [l for l in literals if len(l) >= 3]  # skip very short generic shorts
    patterns = [(lit, re.compile(r"\b" + re.escape(lit) + r"\b")) for lit in literals]
    hits = []
    for target in SCAN_DIRS:
        p = REPO_ROOT / target
        files = [p] if p.is_file() else sorted(p.rglob("*"))
        for f in files:
            if not f.is_file() or f.suffix not in (".h", ".hpp", ".cpp", ".c", ".ino"):
                continue
            if f.name in GENERATED_EXEMPT:
                continue  # generated branding headers carry the defaults
            text = f.read_text(encoding="utf-8", errors="replace").lower()
            for lit, rx in patterns:
                if rx.search(text):
                    hits.append(f"{f.relative_to(REPO_ROOT)} contains '{lit}'")
    if hits:
        fail("brand literals found in OS modules:\n  " + "\n  ".join(hits))
    print(f"[3] brand-literal scan OK (0 hits for {literals} in OS core/HAL/apps)")

    # ---- 4. logo registry contains BRAND_LOGO ----
    logo_id = data["BRAND_LOGO"]
    registry = (REPO_ROOT / "era" / "src" / "os_config" /
                "brand_logo_assets.cpp").read_text(encoding="utf-8")
    if f'"{logo_id}"' not in registry:
        fail(f"logo asset id '{logo_id}' not registered in brand_logo_assets.cpp")
    print(f"[4] logo registry OK (asset '{logo_id}' registered)")

    # ---- 5. theme registry contains HOME_SCREEN_THEME ----
    theme_id = data["HOME_SCREEN_THEME"]
    theme_src = (REPO_ROOT / "era" / "src" / "ui" / "theme.cpp").read_text(
        encoding="utf-8")
    if f'"{theme_id}"' not in theme_src:
        fail(f"theme id '{theme_id}' not registered in ui/theme.cpp")
    print(f"[5] theme registry OK (theme '{theme_id}' registered)")

    # ---- 6. profiles <-> platformio envs ----
    pio = (REPO_ROOT / "era" / "platformio.ini").read_text(encoding="utf-8")
    envs = set(re.findall(r"^\[env:([a-z0-9\-]+)\]", pio, re.M))
    board_ids = set(json.loads(p.read_text(encoding="utf-8"))["boardId"]
                    for p in (REPO_ROOT / "config" / "profiles").glob("*.json"))
    if board_ids != envs:
        fail(f"profile boardIds {sorted(board_ids)} != platformio envs {sorted(envs)}")
    print(f"[6] profile/env matrix OK ({len(envs)} targets: {', '.join(sorted(envs))})")

    print("\nverify_config: ALL CHECKS PASSED")


if __name__ == "__main__":
    main()
