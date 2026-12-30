// ============================================================
// serial_cli.cpp — serial command dispatcher
//
// 0.6.3 SINGLE FACE ENGINE: every face command drives the Dasai Mochi
// pack (facepack::preview / facepack::returnToDefault). The legacy
// emotion/action words are the exact tests-005/006 baseline; the
// parser maps them onto approved pack expressions (see
// command_parser.cpp for the documented table). Each preview is a
// bounded, watchdog-protected transient — a serial command can never
// latch a permanent expression, and playback failure recovers to the
// Default face through the pack supervisor.
// ============================================================
#include "os_core/serial_cli.h"

#include <stdio.h>
#include <string.h>

#include "facepack/dasai_mochi.h"

namespace os {

void SerialCli::begin(Stream* serial, SettingsStore* store,
                      OsSettings* settings, hal::DisplayHAL* display,
                      ClockApp* clockApp, hal::AudioOutput* audio) {
  serial_ = serial;
  store_ = store;
  settings_ = settings;
  display_ = display;
  clockApp_ = clockApp;
  audio_ = audio;
  lineLen_ = 0;
  request_ = CliRequest::NONE;
  activity_ = false;
}

void SerialCli::printHelp() {
  // Baseline help text (tests 005/006) — keep verbatim.
  serial_->println("Emotion: neutral, happy, angry, sad");
  serial_->println("surprised, suspicious, sleepy, love, confused");
  serial_->println("(each plays the nearest Dasai Mochi expression)");
  serial_->println("Actions: dance, sleep, wake");
  serial_->println("look_left, look_right, blink, auto");
  // Additive OS commands.
  serial_->println("OS: info, time_set <unix>, contrast <0-255>");
  // Additive audio commands (PWM-audio profiles; "not present" otherwise).
  serial_->println("Audio: beep <hz>, volume <0-100>");
  // Additive website connection status (additive, 0.4.0).
  serial_->println("Website: wifi");
  // Additive face playback diagnostics (0.6.2).
  serial_->println("Face: face");
}

void SerialCli::dispatch(const ParsedCommand& pc, uint32_t now) {
  switch (pc.command) {
    // ---- face protocol: previews on the single face engine ----
    case Command::EMOTION:
      facepack::preview((uint8_t)pc.arg, now);
      request_ = CliRequest::GO_HOME;  // make the expression visible
      break;
    case Command::AUTO:
      facepack::returnToDefault(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::DANCE:
      facepack::preview((uint8_t)pc.arg, now);  // music
      request_ = CliRequest::GO_HOME;
      break;
    case Command::SLEEP_FACE:
      facepack::preview((uint8_t)pc.arg, now);  // sleepy
      request_ = CliRequest::GO_HOME;
      break;
    case Command::WAKE:
      facepack::returnToDefault(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::LOOK_LEFT:
      facepack::preview((uint8_t)pc.arg, now);  // look-left
      request_ = CliRequest::GO_HOME;
      break;
    case Command::LOOK_RIGHT:
      facepack::preview((uint8_t)pc.arg, now);  // look-right
      request_ = CliRequest::GO_HOME;
      break;
    case Command::BLINK:
      facepack::returnToDefault(now);  // brief rest at Default
      request_ = CliRequest::GO_HOME;
      break;

    // ---- additive OS commands ----
    case Command::INFO: {
      const device::DeviceIdentity& d = device::instance();
      const hw::HardwareProfile& p = hw::profile();
      char buf[96];
      snprintf(buf, sizeof(buf), "os: %s v%s", d.osName, os::FIRMWARE_VERSION);
      serial_->println(buf);
      snprintf(buf, sizeof(buf), "brand: %s model: %s", d.brand->brandName,
               d.brand->robotModelName);
      serial_->println(buf);
      snprintf(buf, sizeof(buf), "device: %s id: %s", d.brand->deviceName,
               d.deviceId);
      serial_->println(buf);
      snprintf(buf, sizeof(buf), "board: %s chip: %s flash: %u bytes",
               p.boardId, p.chipName, (unsigned)p.flashBytes);
      serial_->println(buf);
      snprintf(buf, sizeof(buf), "display: %s pins: SDA=%d SCL=%d touch: GPIO%d",
               display_ ? display_->info() : "none", (int)p.sda, (int)p.scl,
               (int)p.touchPin);
      serial_->println(buf);
      snprintf(buf, sizeof(buf), "face engine: dasai-mochi (only engine)");
      serial_->println(buf);
      break;
    }
    case Command::TIME_SET:
      if (clockApp_ != nullptr && pc.arg > 0) {
        clockApp_->clock().setEpoch((uint32_t)pc.arg, now);
        char buf[40];
        snprintf(buf, sizeof(buf), "time set: %u", (unsigned)pc.arg);
        serial_->println(buf);
      }
      break;
    case Command::CONTRAST:
      if (display_ != nullptr && pc.arg >= 0 && pc.arg <= 255) {
        display_->setContrast((uint8_t)pc.arg);
        settings_->contrast = (uint8_t)pc.arg;
        store_->save(*settings_);
        char buf[32];
        snprintf(buf, sizeof(buf), "contrast: %u", (unsigned)pc.arg);
        serial_->println(buf);
      } else {
        serial_->println("Usage: contrast <0-255>");
      }
      break;
    case Command::BEEP:
      if (audio_ != nullptr && audio_->present() && pc.arg > 0) {
        if (audio_->tone((uint32_t)pc.arg, os::AUDIO_CLI_BEEP_MS)) {
          char buf[32];
          snprintf(buf, sizeof(buf), "beep: %d Hz", (int)pc.arg);
          serial_->println(buf);
        } else {
          serial_->println("Usage: beep <20-20000>");
        }
      } else {
        serial_->println("audio: not present");
      }
      break;
    case Command::VOLUME:
      if (audio_ != nullptr && audio_->present() && pc.arg >= 0 &&
          pc.arg <= 100) {
        audio_->setVolume((uint8_t)pc.arg);
        settings_->volume = (uint8_t)pc.arg;
        store_->save(*settings_);  // volume persists across reboots
        char buf[24];
        snprintf(buf, sizeof(buf), "volume: %d%%", (int)pc.arg);
        serial_->println(buf);
      } else {
        serial_->println("Usage: volume <0-100>");
      }
      break;
    case Command::WIFI:
      if (wifiHook_ != nullptr) {
        wifiHook_(serial_);
      } else {
        serial_->println("wifi: not available");
      }
      break;
    case Command::FACE:
      if (faceHook_ != nullptr) {
        faceHook_(serial_);
      } else {
        serial_->println("face: not available");
      }
      break;
    case Command::HELP:
      printHelp();
      break;

    // ---- unknown (baseline path) ----
    case Command::UNKNOWN:
    default:
      serial_->println("Unknown command!");
      printHelp();
      return;
  }

  serial_->print("Command executed: ");
  serial_->println(pc.word);
}

void SerialCli::poll(uint32_t now) {
  while (serial_->available() > 0) {
    activity_ = true;
    const int c = serial_->read();
    if (c == '\n') {
      line_[lineLen_] = '\0';
      const ParsedCommand pc = CommandParser::parse(line_);
      lineLen_ = 0;
      dispatch(pc, now);
      continue;
    }
    if (c == '\r') continue;
    if (lineLen_ < os::CLI_LINE_MAX - 1) {
      line_[lineLen_++] = (char)c;
    } else {
      lineLen_ = 0;  // overflow: drop the line
      serial_->println("Unknown command!");
      printHelp();
    }
  }
}

}  // namespace os
