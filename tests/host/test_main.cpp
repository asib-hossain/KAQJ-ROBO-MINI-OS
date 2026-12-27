// ============================================================
// test_main.cpp — minimal host test framework
// ============================================================
#include <stdio.h>

int g_pass = 0;
int g_fail = 0;

void report(const char* file, int line, const char* expr, bool ok) {
  if (ok) {
    g_pass++;
  } else {
    g_fail++;
    printf("FAIL %s:%d  %s\n", file, line, expr);
  }
}

void run_config_tests();
void run_profile_tests();
void run_menu_tests();
void run_clock_tests();
void run_command_tests();
void run_game_tests();
void run_settings_tests();

int main() {
  run_config_tests();
  run_profile_tests();
  run_menu_tests();
  run_clock_tests();
  run_command_tests();
  run_game_tests();
  run_settings_tests();
  printf("\nhost tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
