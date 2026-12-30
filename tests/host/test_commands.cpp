// ============================================================
// test_commands.cpp — serial CLI parser (regression contract)
//
// 0.6.3 SINGLE FACE ENGINE: the 9 emotions + 7 actions are the exact
// baseline WORDS of tests 005/006; every word now maps onto an
// approved Dasai Mochi expression (the only face engine). The mapping
// table is asserted against the pack's own wire-name table so a
// renamed/reordered pack vocabulary can never silently break the
// serial contract.
// ============================================================
#include "os_core/command_parser.h"

#include <stdio.h>

#include "facepack/dasai_mochi.h"

#include "test_main.h"

using os::Command;
using os::CommandParser;

namespace {

// Assert the word -> wire-name mapping of command_parser.cpp.
struct WordExpect {
  const char* word;
  const char* expression;  // approved Dasai Mochi wire name
};

const WordExpect kEmotionWords[] = {
    {"neutral", "default"},      {"happy", "smile"},
    {"angry", "angry"},          {"sad", "crying"},
    {"surprised", "shrink"},     {"suspicious", "look-left"},
    {"sleepy", "sleepy"},        {"love", "love"},
    {"confused", "distracted"},  {"curious", "look-right"},
    {"excited", "laugh"},        {"shy", "squint"},
    {"relaxed", "sleepy"},       {"playful", "smirk"},
};

}  // namespace

void run_command_tests() {
  // ---- 9 baseline emotion words (verbatim) -> approved expressions ----
  for (const WordExpect& w : kEmotionWords) {
    const os::ParsedCommand pc = CommandParser::parse(w.word);
    CHECK(pc.command == Command::EMOTION);
    CHECK(pc.hasArg);
    const uint8_t expectIdx = facepack::dasaiExpressionIndex(w.expression);
    CHECK(expectIdx < facepack::DASAI_EXPRESSION_COUNT);
    CHECK((uint8_t)pc.arg == expectIdx);
    CHECK(strcmp(facepack::DASAI_EXPRESSION_NAMES[(uint8_t)pc.arg],
                 w.expression) == 0);
    CHECK(strcmp(pc.word, w.word) == 0);
  }
  // the 9 baseline words are the tests-005/006 regression subset
  CHECK(CommandParser::parse("neutral").command == Command::EMOTION);
  CHECK(CommandParser::parse("happy").command == Command::EMOTION);
  CHECK(CommandParser::parse("confused").command == Command::EMOTION);

  // Emotion lookup helper (index into the approved 25).
  bool ok = false;
  CHECK(CommandParser::expressionFromWord("love", &ok) ==
            facepack::dasaiExpressionIndex("love") &&
        ok);
  CHECK(CommandParser::expressionFromWord("neutral", &ok) ==
            facepack::dasaiExpressionIndex("default") &&
        ok);
  CommandParser::expressionFromWord("elated", &ok);
  CHECK(!ok);
  CHECK(CommandParser::parse("elated").command == Command::UNKNOWN);

  // ---- 7 baseline action words (verbatim) ----
  const os::ParsedCommand dance = CommandParser::parse("dance");
  CHECK(dance.command == Command::DANCE);
  CHECK(dance.hasArg);
  CHECK((uint8_t)dance.arg == facepack::dasaiExpressionIndex("music"));

  const os::ParsedCommand sleepC = CommandParser::parse("sleep");
  CHECK(sleepC.command == Command::SLEEP_FACE);
  CHECK(sleepC.hasArg);
  CHECK((uint8_t)sleepC.arg == facepack::dasaiExpressionIndex("sleepy"));

  CHECK(CommandParser::parse("wake").command == Command::WAKE);
  CHECK(CommandParser::parse("auto").command == Command::AUTO);
  CHECK(CommandParser::parse("blink").command == Command::BLINK);

  const os::ParsedCommand ll = CommandParser::parse("look_left");
  CHECK(ll.command == Command::LOOK_LEFT);
  CHECK(ll.hasArg);
  CHECK((uint8_t)ll.arg == facepack::dasaiExpressionIndex("look-left"));

  const os::ParsedCommand lr = CommandParser::parse("look_right");
  CHECK(lr.command == Command::LOOK_RIGHT);
  CHECK(lr.hasArg);
  CHECK((uint8_t)lr.arg == facepack::dasaiExpressionIndex("look-right"));

  // ---- additive OS commands ----
  const os::ParsedCommand info = CommandParser::parse("info");
  CHECK(info.command == Command::INFO);

  const os::ParsedCommand help = CommandParser::parse("help");
  CHECK(help.command == Command::HELP);

  const os::ParsedCommand ts = CommandParser::parse("time_set 1767225600");
  CHECK(ts.command == Command::TIME_SET);
  CHECK(ts.hasArg);
  CHECK(ts.arg == 1767225600);

  CHECK(CommandParser::parse("time_set").command == Command::UNKNOWN);

  const os::ParsedCommand ct = CommandParser::parse("contrast 128");
  CHECK(ct.command == Command::CONTRAST);
  CHECK(ct.arg == 128);

  const os::ParsedCommand ct2 = CommandParser::parse("contrast 999");
  CHECK(ct2.command == Command::CONTRAST);  // range-checked by dispatcher

  // ---- additive audio commands ----
  const os::ParsedCommand bp = CommandParser::parse("beep 440");
  CHECK(bp.command == Command::BEEP);
  CHECK(bp.hasArg);
  CHECK(bp.arg == 440);
  CHECK(strcmp(bp.word, "beep") == 0);
  CHECK(CommandParser::parse("beep").command == Command::UNKNOWN);
  CHECK(CommandParser::parse("beep abc").command == Command::BEEP);  // dispatcher range-checks

  const os::ParsedCommand vol = CommandParser::parse("volume 75");
  CHECK(vol.command == Command::VOLUME);
  CHECK(vol.hasArg);
  CHECK(vol.arg == 75);
  CHECK(strcmp(vol.word, "volume") == 0);
  CHECK(CommandParser::parse("volume").command == Command::UNKNOWN);
  CHECK(CommandParser::parse("volume -1").command == Command::VOLUME);  // dispatcher range-checks

  CHECK(CommandParser::parse("wifi").command == Command::WIFI);
  CHECK(CommandParser::parse("face").command == Command::FACE);

  // ---- normalization ----
  const os::ParsedCommand padded = CommandParser::parse("  HAPPY  ");
  CHECK(padded.command == Command::EMOTION);
  CHECK((uint8_t)padded.arg == facepack::dasaiExpressionIndex("smile"));
  CHECK(strcmp(padded.word, "happy") == 0);

  CHECK(CommandParser::parse("").command == Command::UNKNOWN);
  CHECK(CommandParser::parse("     ").command == Command::UNKNOWN);
  CHECK(CommandParser::parse(nullptr).command == Command::UNKNOWN);
  CHECK(CommandParser::parse("jump around").command == Command::UNKNOWN);
  CHECK(CommandParser::parse("a very long line that exceeds the buffer size limit for sure indeed yes").command == Command::UNKNOWN);

  // word capture for arg commands (used in exact acks)
  const os::ParsedCommand w = CommandParser::parse("  time_set  42 ");
  CHECK(strcmp(w.word, "time_set") == 0);
}
