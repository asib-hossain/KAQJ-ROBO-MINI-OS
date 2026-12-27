#!/usr/bin/env bash
# ============================================================
# run_host_tests.sh — compile & run the host-side unit tests
#
# Compiles the brand-independent PURE modules (branding, device
# identity, hardware profiles, menu, clock, command parser, game
# logic, settings, theme) with the host g++ and runs the suite.
# ESP-bound modules (display/I2C/NVS/serial streams) are verified by
# the four PlatformIO cross-builds instead.
# ============================================================
set -e
cd "$(dirname "$0")/../.."

# Generated headers must be fresh before compiling.
python3 scripts/generate_config_headers.py --check

CXX=${CXX:-g++}
CXXFLAGS="-std=gnu++17 -Wall -Wextra -Werror -DOS_HOST_TEST -DOS_PROFILE_C3_SSD1306=1"
INC="-Ifirmware/include -Ifirmware/src -Itests/host"

SRCS="
tests/host/test_main.cpp
tests/host/test_config.cpp
tests/host/test_profiles.cpp
tests/host/test_menu.cpp
tests/host/test_clock.cpp
tests/host/test_commands.cpp
tests/host/test_game.cpp
tests/host/test_settings.cpp
firmware/src/os_config/brand_config.cpp
firmware/src/os_config/brand_logo_assets.cpp
firmware/src/os_config/device_identity.cpp
firmware/src/os_config/hardware_profile.cpp
firmware/src/os_core/clock_model.cpp
firmware/src/os_core/command_parser.cpp
firmware/src/os_core/menu_model.cpp
firmware/src/os_core/settings_store.cpp
firmware/src/apps/game_logic.cpp
firmware/src/ui/theme.cpp
"

$CXX $CXXFLAGS $INC $SRCS -o /tmp/mini-os-host-tests
/tmp/mini-os-host-tests
