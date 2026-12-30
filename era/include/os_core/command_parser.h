// ============================================================
// command_parser.h — serial CLI parser (pure, host-testable)
//
// 0.6.3 SINGLE FACE ENGINE: the original Era vector-face engine was
// removed from the firmware, so the legacy serial face vocabulary no
// longer addresses it. Every legacy emotion/action word now maps onto
// the NEAREST approved Dasai Mochi expression (pack index 0..24) and
// plays as a bounded, watchdog-protected preview that always returns
// to Default (see facepack::preview / facepack::returnToDefault).
// The word list itself is unchanged (regression baseline, tests
// 005/006), so existing scripts, dashboards and hardware checks keep
// working — only the renderer behind the words changed.
// The OS-level commands (info, help, time_set, contrast, beep,
// volume, wifi, face) are unchanged.
// Unknown input maps to UNKNOWN (printer prints the baseline
// "Unknown command!" + help text).
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

enum class Command : uint8_t {
  // ---- face protocol words (tests 005/006 baseline) ----
  EMOTION = 0,      // emotion word -> arg = approved pack expression
  AUTO,             // end the current expression -> Default again
  DANCE,            // preview: music
  SLEEP_FACE,       // face action "sleep" -> preview: sleepy
  WAKE,             // face action "wake" -> Default again
  LOOK_LEFT,        // preview: look-left
  LOOK_RIGHT,       // preview: look-right
  BLINK,            // brief return to the resting Default face
  // ---- additive OS commands ----
  INFO,
  HELP,
  TIME_SET,         // "time_set <unix_epoch>"
  CONTRAST,         // "contrast <0..255>"
  BEEP,             // "beep <hz>" - audio test tone (PWM-audio profiles)
  VOLUME,           // "volume <0..100>" - audio volume (PWM-audio profiles)
  WIFI,             // "wifi" - website connection status report (additive)
  FACE,             // "face" - face playback diagnostics (0.6.2)
  UNKNOWN
};

struct ParsedCommand {
  Command command;
  int32_t arg;        // pack expression index / epoch / contrast value
  bool hasArg;
  char word[16];      // lowercased command token (for exact acks)
};

class CommandParser {
 public:
  // Parse a full line (leading/trailing spaces tolerated; lowercased).
  static ParsedCommand parse(const char* line);

  // Legacy emotion word -> approved Dasai Mochi expression index.
  // Exact strings from tests 005/006; documented nearest-expression
  // mapping (see command_parser.cpp). ok=false for unknown words.
  static uint8_t expressionFromWord(const char* word, bool* ok);
};

}  // namespace os
