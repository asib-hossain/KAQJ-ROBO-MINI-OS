# ============================================================
# pio_gen_config.py — PlatformIO pre-build hook (SCons script)
#
# Regenerates firmware/include/os_config/{brand_config_gen.h,
# hardware_profiles_gen.h} from config/*.json before every build so the
# compiled firmware always matches the JSON source of truth. Fails the
# build when config validation rejects the inputs.
# ============================================================
Import("env")

import os
import subprocess
import sys

project_dir = env["PROJECT_DIR"]  # .../firmware
generator = os.path.abspath(
    os.path.join(project_dir, "..", "scripts", "generate_config_headers.py")
)

result = subprocess.run(
    [sys.executable, generator],
    capture_output=True,
    text=True,
)
if result.returncode != 0:
    print(result.stdout, end="")
    print(result.stderr, end="")
    env.Exit(1)
print(result.stdout, end="")
