// ============================================================
// serial_cli.cpp — serial command dispatcher
//
// The baseline command table and all response strings are the exact
// regression contract from tests 005/006. OS extensions are additive.
// ============================================================
#include "os_core/serial_cli.h"

#include <stdio.h>
#include <string.h>

namespace os {

void SerialCli::begin(Stream* serial, ui::FaceEngine* face,
                      SettingsStore* store, OsSettings* settings,
                      hal::DisplayHAL* display, ClockApp* clockApp) {
  serial_ = serial;
  face_ = face;
  store_ = store;
  settings_ = settings;
  display_ = display;
  clockApp_ = clockApp;
  lineLen_ = 0;
  request_ = CliRequest::NONE;
  activity_ = false;
}

void SerialCli::printHelp() {
  // Baseline help text (tests 005/006) — keep verbatim.
  serial_->println("Emotion: neutral, happy, angry, sad");
  serial_->println("surprised, suspicious, sleepy, love, confused");
  serial_->println("Actions: dance, sleep, wake");
  serial_->println("look_left, look_right, blink, auto");
  // Additive OS commands.
  serial_->println("OS: info, time_set <unix>, contrast <0-255>");
}

void SerialCli::dispatch(const ParsedCommand& pc, uint32_t now) {
  switch (pc.command) {
    // ---- existing protocol: 9 emotions (verbatim semantics) ----
    case Command::EMOTION:
      face_->setEmotion((ui::Emotion)pc.arg, now);
      request_ = CliRequest::GO_HOME;  // make the emotion visible
      break;
    case Command::AUTO:
      face_->setAuto(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::DANCE:
      face_->dance(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::SLEEP_FACE:
      face_->sleepAction(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::WAKE:
      face_->wake(now);
      request_ = CliRequest::GO_HOME;
      break;
    case Command::LOOK_LEFT:
      face_->lookLeft();
      request_ = CliRequest::GO_HOME;
      break;
    case Command::LOOK_RIGHT:
      face_->lookRight();
      request_ = CliRequest::GO_HOME;
      break;
    case Command::BLINK:
      face_->blinkOnce(now);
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
