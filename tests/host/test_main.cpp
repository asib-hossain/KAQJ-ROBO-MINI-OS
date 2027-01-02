// ============================================================
// test_main.cpp — minimal host test framework
//
// 0.6.3 SINGLE FACE ENGINE: the original-Era suites (test_emotions,
// test_face_timing, test_touch_mood) are retired with the removed
// engine. test_single_engine proves the new one-engine architecture.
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
void run_audio_tests();
void run_touch_tests();
void run_gyro_tests();
void run_gyro_nav_tests();
void run_startup_nav_tests();
void run_menu_tests();
void run_shell_nav_tests();
void run_clock_tests();
void run_command_tests();
void run_game_tests();
void run_settings_tests();
void run_tune_tests();
void run_games_hub_tests();
void run_gyro_game_tests();
void run_timer_tests();
void run_ui_tests();
void run_era_web_tests();
void run_website_app_tests();
void run_facepack_tests();
void run_mood_tests();
void run_emotion_sound_tests();
void run_glance_eye_follow_tests();
void run_dizzy_gyro_tests();
void run_face_062_tests();
void run_single_engine_tests();

int main() {
  run_config_tests();
  run_profile_tests();
  run_audio_tests();
  run_touch_tests();
  run_gyro_tests();
  run_gyro_nav_tests();
  run_startup_nav_tests();
  run_menu_tests();
  run_shell_nav_tests();
  run_clock_tests();
  run_command_tests();
  run_game_tests();
  run_settings_tests();
  run_tune_tests();
  run_games_hub_tests();
  run_gyro_game_tests();
  run_timer_tests();
  run_ui_tests();
  run_era_web_tests();
  run_website_app_tests();
  run_facepack_tests();
  run_mood_tests();
  run_emotion_sound_tests();
  run_glance_eye_follow_tests();
  run_dizzy_gyro_tests();
  run_face_062_tests();
  run_single_engine_tests();
  printf("\nhost tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
