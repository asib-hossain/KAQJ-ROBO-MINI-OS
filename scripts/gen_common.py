"""gen_common.py — shared helpers for the config header generators."""
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
CONFIG_DIR = REPO_ROOT / "config"
PROFILES_DIR = CONFIG_DIR / "profiles"
OUT_DIR = REPO_ROOT / "firmware" / "include" / "os_config"

BANNER = """// ============================================================
// GENERATED FILE - DO NOT EDIT BY HAND.
// Source of truth: {source}
// Regenerate with: python3 scripts/generate_config_headers.py
// (The PlatformIO pre-build script re-runs this automatically.)
// ============================================================
#pragma once
"""


def fail(msg):
    print(f"generate_config_headers: ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def esc(s):
    """Escape a string for a C++ string literal (ASCII-safe)."""
    out = s.replace("\\", "\\\\").replace('"', '\\"')
    if any(ord(c) > 126 or ord(c) < 32 for c in out):
        fail(f"non-ASCII/control characters in config value: {s!r}")
    return out


def parse_addr(s):
    try:
        return int(s, 16) if s.lower().startswith("0x") else int(s)
    except ValueError:
        fail(f"invalid I2C address: {s!r}")


def write_out(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8", newline="\n")
    print(f"generated {path.relative_to(REPO_ROOT)}")


def check_out(path, content):
    if not path.exists() or path.read_text(encoding="utf-8") != content:
        print(f"generate_config_headers: STALE generated header: "
              f"{path.relative_to(REPO_ROOT)}")
        print("Run: python3 scripts/generate_config_headers.py")
        sys.exit(1)
