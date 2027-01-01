#!/usr/bin/env bash
# ============================================================
# run_host_tests.sh — compile & run the host-side unit tests
#
# Compiles the brand-independent PURE modules (branding, device
# identity, hardware profiles, menu, clock, command parser, game
# logic, timer, touch decoder, face engine, list view, boot screen,
# tune sequencer) with the host g++ and runs the suite. Adafruit_GFX
# is provided by tests/host/gfx-stub (1-bit framebuffer stand-in).
# ESP-bound modules (I2C/NVS/serial streams) are verified by the
# PlatformIO cross-builds instead.
# ============================================================
set -e
cd "$(dirname "$0")/../.."

# Generated headers must be fresh before compiling.
python3 scripts/generate_config_headers.py --check

CXX=${CXX:-g++}
CXXFLAGS="-std=gnu++17 -Wall -Wextra -Werror -DOS_HOST_TEST -DOS_PROFILE_C3_SSD1306=1"
INC="-Itests/host/gfx-stub -Iera/include -Iera/src -Itests/host"

SRCS="
tests/host/test_main.cpp
tests/host/device_instance_stub.cpp
tests/host/platform_store_stub.cpp
tests/host/test_config.cpp
tests/host/test_profiles.cpp
tests/host/test_audio.cpp
tests/host/test_touch.cpp
tests/host/test_gyro.cpp
tests/host/test_gyro_nav.cpp
tests/host/test_startup_nav.cpp
tests/host/test_menu.cpp
tests/host/test_shell_nav.cpp
tests/host/test_clock.cpp
tests/host/test_commands.cpp
tests/host/test_game.cpp
tests/host/test_settings.cpp
tests/host/test_tune.cpp
tests/host/test_dizzy_gyro.cpp
tests/host/test_gyro_game.cpp
tests/host/test_games_hub.cpp
tests/host/test_timer.cpp
tests/host/test_ui.cpp
tests/host/test_era_web.cpp
tests/host/test_website_app.cpp
tests/host/test_facepack.cpp
tests/host/test_mood.cpp
tests/host/test_emotion_sound.cpp
tests/host/test_glance_eye_follow.cpp
tests/host/test_face_062.cpp
tests/host/test_single_engine.cpp
era/src/os_config/brand_config.cpp
era/src/os_config/brand_logo_assets.cpp
era/src/os_config/device_identity.cpp
era/src/os_config/hardware_profile.cpp
era/src/hal/audio_pwm.cpp
era/src/hal/touch_decoder.cpp
era/src/hal/gyro_math.cpp
era/src/hal/gyro_dizzy.cpp
era/src/hal/tune.cpp
era/src/os_core/clock_model.cpp
era/src/os_core/command_parser.cpp
era/src/os_core/menu_model.cpp
era/src/os_core/shell_nav.cpp
era/src/os_core/settings_store.cpp
era/src/apps/app_registry.cpp
era/src/apps/clock_app.cpp
era/src/apps/game_app.cpp
era/src/apps/sound_test_app.cpp
era/src/apps/game_logic.cpp
era/src/apps/gyro_game_logic.cpp
era/src/apps/reaction_logic.cpp
era/src/apps/timer_model.cpp
era/src/apps/timer_app.cpp
era/src/apps/games_hub.cpp
era/src/apps/settings_app.cpp
era/src/apps/website_app.cpp
era/src/facepack/dasai_mochi.cpp
era/src/facepack/mood_engine.cpp
era/src/facepack/eye_follow.cpp
era/src/facepack/dasai_mochi_data.cpp
era/src/ui/theme.cpp
era/src/net/json_lite.cpp
era/src/net/era_config.cpp
era/src/net/era_web_store.cpp
era/src/net/era_sync.cpp
era/src/ui/list_view.cpp
era/src/ui/boot_screen.cpp
era/src/ui/main_menu.cpp
"
# 0.6.3 SINGLE FACE ENGINE: era/src/ui/face_engine*.cpp (the original
# Era vector face engine) are DELETED and no longer compiled. The old
# test_emotions / test_face_timing / test_touch_mood suites retired
# with the engine; test_single_engine proves the new architecture.
# Games Hub update: era/src/apps/tap_logic.cpp and
# era/src/apps/memory_logic.cpp are DELETED with the removed games —
# their suite coverage moved into the rewritten test_games_hub.cpp
# and the new test_gyro_game.cpp.

$CXX $CXXFLAGS $INC $SRCS -o /tmp/mini-os-host-tests -lm
/tmp/mini-os-host-tests
