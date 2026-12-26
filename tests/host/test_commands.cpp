// ============================================================
// test_commands.cpp — serial CLI parser (regression contract)
//
// The 9 emotions + 7 actions are the exact baseline of tests 005/006;
// OS commands are additive extensions.
// ============================================================
#include "os_core/command_parser.h"

#include "test_main.h"

using os::Command;
using os::CommandParser;
using ui::Emotion;

void run_command_tests() {
  // ---- 9 emotions (verbatim baseline words) ----
  const char* words[] = {"neutral", "happy",    "angry",     "sad",
                         "surprised", "suspicious", "sleepy", "love",
                         "confused"};
  const Emotion expected[] = {
      Emotion::NEUTRAL, Emotion::HAPPY,     Emotion::ANGRY,
      Emotion::SAD,     Emotion::SURPRISED, Emotion::SUSPICIOUS,
      Emotion::SLEEPY,  Emotion::LOVE,      Emotion::CONFUSED};
  for (int i = 0; i < 9; i++) {
    const os::ParsedCommand pc = CommandParser::parse(words[i]);
    CHECK(pc.command == Command::EMOTION);
    CHECK(pc.hasArg);
    CHECK((Emotion)pc.arg == expected[i]);
    CHECK(strcmp(pc.word, words[i]) == 0);
  }

  // Emotion lookup helper.
  bool ok = false;
  CHECK(CommandParser::emotionFromWord("love", &ok) == Emotion::LOVE && ok);
  CommandParser::emotionFromWord("elated", &ok);
  CHECK(!ok);

  // ---- 7 actions (verbatim baseline words) ----
  struct {
    const char* line;
    Command cmd;
  } actions[] = {
      {"auto", Command::AUTO},         {"dance", Command::DANCE},
      {"sleep", Command::SLEEP_FACE},  {"wake", Command::WAKE},
      {"look_left", Command::LOOK_LEFT},
      {"look_right", Command::LOOK_RIGHT},
      {"blink", Command::BLINK},
  };
  for (const auto& a : actions) {
    const os::ParsedCommand pc = CommandParser::parse(a.line);
    CHECK(pc.command == a.cmd);
    CHECK(strcmp(pc.word, a.line) == 0);
  }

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

  // ---- normalization ----
  const os::ParsedCommand padded = CommandParser::parse("  HAPPY  ");
  CHECK(padded.command == Command::EMOTION);
  CHECK((Emotion)padded.arg == Emotion::HAPPY);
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
