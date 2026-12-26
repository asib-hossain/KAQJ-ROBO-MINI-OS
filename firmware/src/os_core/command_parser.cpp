// ============================================================
// command_parser.cpp — serial CLI parser implementation
// ============================================================
#include "os_core/command_parser.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace os {

namespace {

// Match the exact emotion word list of tests 005/006.
struct EmotionWord {
  const char* word;
  ui::Emotion emotion;
};

const EmotionWord EMOTION_WORDS[] = {
    {"neutral", ui::Emotion::NEUTRAL},   {"happy", ui::Emotion::HAPPY},
    {"angry", ui::Emotion::ANGRY},       {"sad", ui::Emotion::SAD},
    {"surprised", ui::Emotion::SURPRISED},
    {"suspicious", ui::Emotion::SUSPICIOUS},
    {"sleepy", ui::Emotion::SLEEPY},     {"love", ui::Emotion::LOVE},
    {"confused", ui::Emotion::CONFUSED},
};

void trimLower(char* s) {
  // trim leading
  char* p = s;
  while (*p && isspace((unsigned char)*p)) p++;
  // trim trailing
  char* e = p + strlen(p);
  while (e > p && isspace((unsigned char)e[-1])) e--;
  *e = '\0';
  // lowercase in place (may shift left by leading spaces)
  if (p != s) memmove(s, p, e - p + 1);
  for (char* c = s; *c; c++) *c = (char)tolower((unsigned char)*c);
}

}  // namespace

ui::Emotion CommandParser::emotionFromWord(const char* word, bool* ok) {
  *ok = false;
  for (const EmotionWord& ew : EMOTION_WORDS) {
    if (strcmp(word, ew.word) == 0) {
      *ok = true;
      return ew.emotion;
    }
  }
  return ui::Emotion::NEUTRAL;
}

ParsedCommand CommandParser::parse(const char* line) {
  ParsedCommand unknown{};
  unknown.command = Command::UNKNOWN;
  unknown.arg = 0;
  unknown.hasArg = false;
  unknown.word[0] = '\0';

  char buf[64];
  if (line == nullptr || strlen(line) >= sizeof(buf)) return unknown;
  strcpy(buf, line);
  trimLower(buf);
  if (buf[0] == '\0') return unknown;

  // Split "cmd arg".
  char* space = strchr(buf, ' ');
  char* argStr = nullptr;
  if (space != nullptr) {
    *space = '\0';
    argStr = space + 1;
    while (*argStr == ' ') argStr++;
    if (*argStr == '\0') argStr = nullptr;
  }
  const char* cmd = buf;

  ParsedCommand result;
  result.command = Command::UNKNOWN;
  result.arg = 0;
  result.hasArg = false;
  strncpy(result.word, cmd, sizeof(result.word) - 1);
  result.word[sizeof(result.word) - 1] = '\0';

  // ---- existing protocol: emotions (verbatim words) ----
  bool ok = false;
  ui::Emotion em = emotionFromWord(cmd, &ok);
  if (ok) {
    result.command = Command::EMOTION;
    result.arg = (int32_t)em;
    result.hasArg = true;
    return result;
  }

  // ---- existing protocol: actions ----
  if (strcmp(cmd, "auto") == 0) { result.command = Command::AUTO; return result; }
  if (strcmp(cmd, "dance") == 0) { result.command = Command::DANCE; return result; }
  if (strcmp(cmd, "sleep") == 0) { result.command = Command::SLEEP_FACE; return result; }
  if (strcmp(cmd, "wake") == 0) { result.command = Command::WAKE; return result; }
  if (strcmp(cmd, "look_left") == 0) { result.command = Command::LOOK_LEFT; return result; }
  if (strcmp(cmd, "look_right") == 0) { result.command = Command::LOOK_RIGHT; return result; }
  if (strcmp(cmd, "blink") == 0) { result.command = Command::BLINK; return result; }

  // ---- additive OS commands ----
  if (strcmp(cmd, "info") == 0) { result.command = Command::INFO; return result; }
  if (strcmp(cmd, "help") == 0) { result.command = Command::HELP; return result; }
  if (strcmp(cmd, "time_set") == 0) {
    if (argStr == nullptr) return result;  // UNKNOWN without the arg
    result.command = Command::TIME_SET;
    result.arg = (int32_t)strtoul(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }
  if (strcmp(cmd, "contrast") == 0) {
    if (argStr == nullptr) return result;
    result.command = Command::CONTRAST;
    result.arg = (int32_t)strtol(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }

  return result;
}

}  // namespace os
