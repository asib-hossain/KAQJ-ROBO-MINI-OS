// ============================================================
// serial_cli.h — serial command dispatcher (ESP-side)
//
// Reads lines from the console and dispatches through CommandParser.
// OUTPUT CONTRACT (regression baseline, tests 005/006):
//   known command  -> "Command executed: <cmd>"
//   unknown input  -> "Unknown command!" + baseline help lines
// Additive OS commands (info, help, time_set, contrast) and additive
// audio commands (beep, volume) use the same ack line.
// 0.6.3 SINGLE FACE ENGINE: the face commands drive the Dasai Mochi
// pack directly (facepack::preview / returnToDefault) — the original
// Era face engine no longer exists.
// ============================================================
#pragma once

#include <stdint.h>

#include <Stream.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "hal/audio_hal.h"
#include "hal/display_hal.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/command_parser.h"
#include "os_core/os_constants.h"
#include "os_core/settings_store.h"

namespace os {

enum class CliRequest : uint8_t {
  NONE = 0,
  GO_HOME,     // face command applied -> show the face
  GO_SLEEP,    // power sleep requested (kept distinct from face "sleep")
};

class SerialCli {
 public:
  void begin(Stream* serial, SettingsStore* store, OsSettings* settings,
             hal::DisplayHAL* display, ClockApp* clockApp,
             hal::AudioOutput* audio);

  // Read + dispatch all pending lines. Sets request_ when the shell
  // must change screens, and marks power serial activity via flag.
  void poll(uint32_t now);

  CliRequest request() const { return request_; }
  void clearRequest() { request_ = CliRequest::NONE; }
  bool sawSerialActivity() const { return activity_; }
  void clearActivity() { activity_ = false; }

  // Additive `wifi` command: the website layer registers a status
  // printer at boot; without it the command answers "not available".
  using WifiHook = void (*)(Stream* serial);
  void setWifiHook(WifiHook hook) { wifiHook_ = hook; }

  // Additive `face` command (0.6.2): the shell registers a diagnostics
  // printer at boot that reports the active face engine, current
  // expression, animation id, frame index, player state, display
  // owner, transient reaction state, watchdog state and the last
  // playback error. Without it the command answers "not available".
  using FaceHook = void (*)(Stream* serial);
  void setFaceHook(FaceHook hook) { faceHook_ = hook; }

 private:
  void dispatch(const ParsedCommand& pc, uint32_t now);
  void printHelp();

  Stream* serial_;
  SettingsStore* store_;
  OsSettings* settings_;
  hal::DisplayHAL* display_;
  ClockApp* clockApp_;
  hal::AudioOutput* audio_;
  char line_[os::CLI_LINE_MAX];
  size_t lineLen_;
  CliRequest request_;
  bool activity_;
  WifiHook wifiHook_ = nullptr;
  FaceHook faceHook_ = nullptr;
};

}  // namespace os
