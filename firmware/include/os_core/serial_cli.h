// ============================================================
// serial_cli.h — serial command dispatcher (ESP-side)
//
// Reads lines from the console and dispatches through CommandParser.
// OUTPUT CONTRACT (regression baseline, tests 005/006):
//   known command  -> "Command executed: <cmd>"
//   unknown input  -> "Unknown command!" + baseline help lines
// Additive OS commands (info, help, time_set, contrast) use the same
// ack line. Face-protocol semantics are unchanged.
// ============================================================
#pragma once

#include <stdint.h>

#include <Stream.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "hal/display_hal.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/command_parser.h"
#include "os_core/os_constants.h"
#include "os_core/settings_store.h"
#include "ui/face_engine.h"

namespace os {

enum class CliRequest : uint8_t {
  NONE = 0,
  GO_HOME,     // face command applied -> show the face
  GO_SLEEP,    // power sleep requested (kept distinct from face "sleep")
};

class SerialCli {
 public:
  void begin(Stream* serial, ui::FaceEngine* face, SettingsStore* store,
             OsSettings* settings, hal::DisplayHAL* display,
             ClockApp* clockApp);

  // Read + dispatch all pending lines. Sets request_ when the shell
  // must change screens, and marks power serial activity via flag.
  void poll(uint32_t now);

  CliRequest request() const { return request_; }
  void clearRequest() { request_ = CliRequest::NONE; }
  bool sawSerialActivity() const { return activity_; }
  void clearActivity() { activity_ = false; }

 private:
  void dispatch(const ParsedCommand& pc, uint32_t now);
  void printHelp();

  Stream* serial_;
  ui::FaceEngine* face_;
  SettingsStore* store_;
  OsSettings* settings_;
  hal::DisplayHAL* display_;
  ClockApp* clockApp_;
  char line_[os::CLI_LINE_MAX];
  size_t lineLen_;
  CliRequest request_;
  bool activity_;
};

}  // namespace os
