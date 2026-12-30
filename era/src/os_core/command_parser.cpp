// ============================================================
// command_parser.cpp — serial CLI parser implementation
//
// 0.6.3: the legacy face words are re-pointed at the approved Dasai
// Mochi expression set (the only face engine). The word → expression
// mapping below is the documented nearest-equivalent table; every
// target is an approved pack index, so the parser can never emit an
// invalid expression id. Host tests assert the table against the
// pack's own wire-name table (test_commands.cpp).
// ============================================================
#include "os_core/command_parser.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "facepack/dasai_mochi.h"

namespace os {

namespace {

// Legacy word -> approved Dasai Mochi wire name. Nearest visual
// equivalent of the removed original Era face; every entry is
// resolved through dasaiExpressionIndex() at parse time, so an
// unrecognized name would fail closed instead of drawing garbage.
struct FaceWord {
  const char* word;
  const char* expression;  // approved Dasai Mochi wire name
};

const FaceWord FACE_WORDS[] = {
    // ---- 9 baseline emotions (tests 005/006 words, verbatim) ----
    {"neutral", "default"},      // resting face
    {"happy", "smile"},
    {"angry", "angry"},
    {"sad", "crying"},
    {"surprised", "shrink"},     // startled jump reaction
    {"suspicious", "look-left"}, // the side-eye
    {"sleepy", "sleepy"},
    {"love", "love"},
    {"confused", "distracted"},
    // ---- additive extension words (serial indices 9..13) ----
    {"curious", "look-right"},   // glancing around
    {"excited", "laugh"},
    {"shy", "squint"},
    {"relaxed", "sleepy"},
    {"playful", "smirk"},
};

// Legacy face actions -> approved expressions (`auto`/`wake` are
// handled by the dispatcher as returnToDefault, no expression needed).
const FaceWord ACTION_WORDS[] = {
    {"dance", "music"},
    {"sleep", "sleepy"},
    {"look_left", "look-left"},
    {"look_right", "look-right"},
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

bool wordExpression(const FaceWord* table, size_t count, const char* word,
                    uint8_t* outIdx) {
  for (size_t i = 0; i < count; i++) {
    if (strcmp(word, table[i].word) == 0) {
      const uint8_t idx = facepack::dasaiExpressionIndex(table[i].expression);
      if (idx >= facepack::DASAI_EXPRESSION_COUNT) return false;  // fail closed
      *outIdx = idx;
      return true;
    }
  }
  return false;
}

}  // namespace

uint8_t CommandParser::expressionFromWord(const char* word, bool* ok) {
  uint8_t idx = 0;
  *ok = wordExpression(FACE_WORDS,
                       sizeof(FACE_WORDS) / sizeof(FACE_WORDS[0]), word,
                       &idx);
  return idx;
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

  // ---- face protocol: emotions (baseline words, pack renderer) ----
  bool ok = false;
  uint8_t expr = expressionFromWord(cmd, &ok);
  if (ok) {
    result.command = Command::EMOTION;
    result.arg = (int32_t)expr;
    result.hasArg = true;
    return result;
  }

  // ---- face protocol: actions (baseline words, pack renderer) ----
  uint8_t actExpr = 0;
  if (strcmp(cmd, "auto") == 0) { result.command = Command::AUTO; return result; }
  if (strcmp(cmd, "dance") == 0 || strcmp(cmd, "sleep") == 0 ||
      strcmp(cmd, "look_left") == 0 || strcmp(cmd, "look_right") == 0) {
    if (wordExpression(ACTION_WORDS,
                       sizeof(ACTION_WORDS) / sizeof(ACTION_WORDS[0]), cmd,
                       &actExpr)) {
      result.command = strcmp(cmd, "dance") == 0   ? Command::DANCE
                       : strcmp(cmd, "sleep") == 0 ? Command::SLEEP_FACE
                       : strcmp(cmd, "look_left") == 0 ? Command::LOOK_LEFT
                                                       : Command::LOOK_RIGHT;
      result.arg = (int32_t)actExpr;
      result.hasArg = true;
      return result;
    }
  }
  if (strcmp(cmd, "wake") == 0) { result.command = Command::WAKE; return result; }
  if (strcmp(cmd, "blink") == 0) { result.command = Command::BLINK; return result; }

  // ---- additive OS commands ----
  if (strcmp(cmd, "info") == 0) { result.command = Command::INFO; return result; }
  if (strcmp(cmd, "help") == 0) { result.command = Command::HELP; return result; }
  if (strcmp(cmd, "face") == 0) { result.command = Command::FACE; return result; }
  if (strcmp(cmd, "time_set") == 0) {
    if (argStr == nullptr) return result;  // UNKNOWN without the arg
    result.command = Command::TIME_SET;
    result.arg = (int32_t)strtoul(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }
  if (strcmp(cmd, "contrast") == 0) {
    if (argStr == nullptr) return result;  // UNKNOWN without the arg
    result.command = Command::CONTRAST;
    result.arg = (int32_t)strtol(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }
  if (strcmp(cmd, "beep") == 0) {
    if (argStr == nullptr) return result;  // UNKNOWN without the arg
    result.command = Command::BEEP;
    result.arg = (int32_t)strtol(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }
  if (strcmp(cmd, "volume") == 0) {
    if (argStr == nullptr) return result;  // UNKNOWN without the arg
    result.command = Command::VOLUME;
    result.arg = (int32_t)strtol(argStr, nullptr, 10);
    result.hasArg = true;
    return result;
  }
  if (strcmp(cmd, "wifi") == 0) { result.command = Command::WIFI; return result; }

  return result;
}

}  // namespace os
