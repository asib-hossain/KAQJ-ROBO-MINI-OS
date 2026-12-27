// ============================================================
// command_parser.h — serial CLI parser (pure, host-testable)
//
// Parses one serial line into a typed command. The 9 emotions, `auto`
// and the 6 remaining actions are the EXACT regression baseline of
// tests 005/006 (strings and semantics unchanged). The four OS-level
// commands are ADDITIVE extensions (info, help, time_set, contrast).
// Unknown input maps to UNKNOWN (printer prints the baseline
// "Unknown command!" + help text).
// ============================================================
#pragma once

#include <stdint.h>

#include "ui/face_types.h"

namespace os {

enum class Command : uint8_t {
  // ---- existing protocol (tests 005/006), verbatim ----
  EMOTION = 0,      // 9 emotion words -> arg = ui::Emotion
  AUTO,             // resume automatic emotion sequence
  DANCE,
  SLEEP_FACE,       // face action "sleep" (sleepy expression)
  WAKE,             // face action "wake" (neutral) — also wakes power sleep
  LOOK_LEFT,
  LOOK_RIGHT,
  BLINK,
  // ---- additive OS commands ----
  INFO,
  HELP,
  TIME_SET,         // "time_set <unix_epoch>"
  CONTRAST,         // "contrast <0..255>"
  UNKNOWN
};

struct ParsedCommand {
  Command command;
  int32_t arg;        // emotion index / epoch / contrast value
  bool hasArg;
  char word[16];      // lowercased command token (for exact acks)
};

class CommandParser {
 public:
  // Parse a full line (leading/trailing spaces tolerated; lowercased).
  static ParsedCommand parse(const char* line);

  // Baseline emotion word -> Emotion (exact strings from tests 005/006).
  static ui::Emotion emotionFromWord(const char* word, bool* ok);
};

}  // namespace os
