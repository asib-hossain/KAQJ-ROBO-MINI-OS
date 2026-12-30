#!/usr/bin/env python3
"""gen_profiles_header.py — writes hardware_profiles_gen.h from config/profiles.

One compile-time HardwareProfile constant per board target; selection
happens via OS_PROFILE_* macros in era/platformio.ini. Hardware
configuration is deliberately separate from brand identity.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_common import (BANNER, OUT_DIR, PROFILES_DIR, check_out, esc, fail,  # noqa: E402
                        parse_addr, write_out)

VALID_CHIPS = {"esp32": "ChipFamily::ESP32", "esp32-c3": "ChipFamily::ESP32_C3", "esp32-s3": "ChipFamily::ESP32_S3"}
VALID_DISPLAYS = {"ssd1306": "DisplayDriver::SSD1306", "sh1106": "DisplayDriver::SH1106"}
VALID_TOUCH = {"none": "TouchType::NONE", "digital": "TouchType::DIGITAL"}
VALID_AUDIO = {"none": "AudioOutputType::NONE", "pwm": "AudioOutputType::PWM"}

# What the PWM pin physically drives. "amplifier" = analog-input amp board
# (e.g. PAM8403), "passive-buzzer" = buzzer driven directly from the GPIO.
# Informational only (boot/docs); the PWM/LEDC path is identical.
VALID_AUDIO_DEVICES = {"none", "amplifier", "passive-buzzer"}

# Profiles without an "audio" section get this default (no audio output;
# all legacy profile JSONs stay valid unchanged).
DEFAULT_AUDIO = {"type": "none", "device": "none", "pin": -1, "volume": 50,
                 "maxDutyPercent": 50}
# PWM profiles that do not name a device keep the historical default: an
# analog amplifier input. maxDutyPercent 50 = the original 50%-of-full-scale
# duty ceiling, so legacy profiles keep their exact tone behavior.
DEFAULT_PWM_DEVICE = "amplifier"
DEFAULT_MAX_DUTY_PERCENT = 50


def load_profile(path):
    try:
        d = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        fail(f"cannot read {path}: {e}")
    for key in ("boardId", "chip", "flashBytes", "display", "i2c", "touch", "gyro", "status"):
        if key not in d:
            fail(f"{path.name}: missing field '{key}'")
    if d["chip"] not in VALID_CHIPS:
        fail(f"{path.name}: unsupported chip '{d['chip']}'")
    if d["display"]["driver"] not in VALID_DISPLAYS:
        fail(f"{path.name}: unsupported display driver '{d['display']['driver']}'")
    if d["touch"]["type"] not in VALID_TOUCH:
        fail(f"{path.name}: unsupported touch type '{d['touch']['type']}'")
    addr = parse_addr(d["display"]["i2cAddress"])
    if not 0x08 <= addr <= 0x77:
        fail(f"{path.name}: display I2C address {addr:#x} out of range")
    # ---- optional audio section (backward compatible) ----
    audio = dict(d.get("audio", DEFAULT_AUDIO))
    if audio["type"] not in VALID_AUDIO:
        fail(f"{path.name}: unsupported audio type '{audio['type']}'")
    if not isinstance(audio["volume"], int) or not 0 <= audio["volume"] <= 100:
        fail(f"{path.name}: audio volume must be an integer 0..100")
    if audio["type"] == "pwm" and not isinstance(audio["pin"], int):
        fail(f"{path.name}: pwm audio requires an integer GPIO pin")
    # Optional PWM device description (defaults keep legacy profiles valid).
    audio.setdefault("device",
                     DEFAULT_PWM_DEVICE if audio["type"] == "pwm" else "none")
    if audio["device"] not in VALID_AUDIO_DEVICES:
        fail(f"{path.name}: unsupported audio device '{audio['device']}'")
    if audio["type"] == "none" and audio["device"] != "none":
        fail(f"{path.name}: audio device '{audio['device']}' needs audio type pwm")
    # Optional duty-depth ceiling (percent of full scale at volume 100).
    # 50% is the most useful square-wave drive; values below it reduce the
    # average current into the pin load (GPIO/buzzer protection).
    audio.setdefault("maxDutyPercent", DEFAULT_MAX_DUTY_PERCENT)
    if not isinstance(audio["maxDutyPercent"], int) or \
            not 1 <= audio["maxDutyPercent"] <= 50:
        fail(f"{path.name}: audio maxDutyPercent must be an integer 1..50")
    d["audio"] = audio
    pins = [d["i2c"]["sda"], d["i2c"]["scl"], d["touch"]["pin"], audio["pin"]]
    for p in pins:  # C3 safe range 0..21 (flash pins 11..17 reserved), S3 0..48
        if p != -1 and not (0 <= p <= 48):
            fail(f"{path.name}: GPIO {p} out of range")
    if d["chip"] == "esp32-c3":
        for p in pins:
            if 11 <= p <= 17:
                fail(f"{path.name}: GPIO {p} reserved for internal flash on ESP32-C3")
    if d["chip"] == "esp32":
        for p in pins:
            if 6 <= p <= 11:
                fail(f"{path.name}: GPIO {p} reserved for SPI flash on ESP32")
    if audio["type"] == "pwm" and audio["pin"] < 0:
        fail(f"{path.name}: pwm audio requires a GPIO pin (got {audio['pin']})")
    # Audio output must not collide with the I2C bus or the touch input.
    assigned = [p for p in pins[:3] if p >= 0]
    if audio["type"] == "pwm" and audio["pin"] in assigned:
        fail(f"{path.name}: audio GPIO {audio['pin']} collides with an assigned pin {assigned}")
    return d


def symbol_for(board_id):
    return "PROFILE_" + board_id.upper().replace("-", "_")


def gen_profiles_header(profiles):
    L = [BANNER.format(source="config/profiles/*.json"), "#include <stdint.h>",
         '#include "os_config/hardware_profile.h"\n']
    L.append("// Hardware profiles - one compile-time constant per board target.")
    L.append("// Selected per build via OS_PROFILE_* macros in era/platformio.ini.")
    L.append("// Hardware configuration is deliberately separate from brand identity.")
    L.append("namespace hw {\nnamespace profiles {\n")
    for p in profiles:
        disp, gyro, touch, audio = p["display"], p["gyro"], p["touch"], p["audio"]
        L.append(f"// boardId: {p['boardId']}")
        L.append(f"// pins status:      {p['status']['pins']}")
        L.append(f"// hw validation:    {p['status']['hardwareValidation']}")
        L.append(f"static constexpr HardwareProfile {symbol_for(p['boardId'])} = {{")
        rows = [
            ("boardId", f'"{esc(p["boardId"])}"'),
            ("chip", VALID_CHIPS[p["chip"]]),
            ("chipName", f'"{p["chip"].upper()}"'),
            ("flashBytes", f'{p["flashBytes"]}u'),
            ("display", VALID_DISPLAYS[disp["driver"]]),
            ("displayWidth", f'{disp["width"]}u'),
            ("displayHeight", f'{disp["height"]}u'),
            ("i2cAddress", f'0x{parse_addr(disp["i2cAddress"]):02X}u'),
            ("sda", str(p["i2c"]["sda"])),
            ("scl", str(p["i2c"]["scl"])),
            ("touch", VALID_TOUCH[touch["type"]]),
            ("touchPin", str(touch["pin"])),
            ("touchActive", f'{touch["activeLevel"]}u'),
            ("gyroPresent", "true" if gyro["present"] else "false"),
            ("gyroDriver", f'"{gyro["driver"]}"'),
            ("gyroI2cAddr", f'0x{parse_addr(gyro["i2cAddress"]):02X}u'),
            ("audio", VALID_AUDIO[audio["type"]]),
            ("audioDevice", f'"{esc(audio["device"])}"'),
            ("audioPin", str(audio["pin"])),
            ("audioVolume", f'{audio["volume"]}u'),
            ("audioMaxDuty", f'{audio["maxDutyPercent"]}u'),
            ("pinStatus", f'"{esc(p["status"]["pins"])}"'),
            ("hwStatus", f'"{esc(p["status"]["hardwareValidation"])}"'),
        ]
        for name, val in rows:
            L.append(f"  /* {name:<14} */ {val},")
        L.append("};\n")
    L.append("}  // namespace profiles\n}  // namespace hw\n")
    return "\n".join(L)


def main():
    check = "--check" in sys.argv
    paths = sorted(PROFILES_DIR.glob("*.json"))
    if not paths:
        fail("no hardware profiles found in config/profiles/")
    profiles = [load_profile(p) for p in paths]
    ids = [p["boardId"] for p in profiles]
    if len(ids) != len(set(ids)):
        fail("duplicate boardId in profiles")
    header = gen_profiles_header(profiles)
    out = OUT_DIR / "hardware_profiles_gen.h"
    if check:
        check_out(out, header)
    else:
        write_out(out, header)


if __name__ == "__main__":
    main()
