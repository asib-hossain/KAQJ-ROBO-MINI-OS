#!/usr/bin/env python3
"""generate_config_headers.py — dispatcher for the config header generators.

Runs gen_brand_header.py (config/brand.json -> brand_config_gen.h) and
gen_profiles_header.py (config/profiles/*.json -> hardware_profiles_gen.h).
With --check both generators verify their outputs are fresh instead of
writing (exit 1 when stale).
"""
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
GENERATORS = ["gen_brand_header.py", "gen_profiles_header.py"]


def main():
    check = "--check" in sys.argv
    extra = ["--check"] if check else []
    for gen in GENERATORS:
        r = subprocess.run([sys.executable, str(HERE / gen)] + extra,
                           capture_output=True, text=True)
        print(r.stdout, end="")
        if r.stderr:
            print(r.stderr, end="")
        if r.returncode != 0:
            sys.exit(1)


if __name__ == "__main__":
    main()
