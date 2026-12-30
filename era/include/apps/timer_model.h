// ============================================================
// timer_model.h — offline countdown timer model (pure, host-testable)
//
// Touch + gyro control mapping (implemented by TimerApp):
//   SET     — TAP or gyro DOWN cycles the duration preset forward,
//             gyro UP = previous preset, MEDIUM_HOLD starts
//   RUNNING — TAP pauses, MEDIUM_HOLD resets to SET
//   PAUSED  — TAP resumes, MEDIUM_HOLD resets to SET
//   DONE    — TAP acknowledges (stops the alert, back to SET)
// LONG_HOLD returns to the menu (shell). Fully non-blocking: the
// countdown advances from tick(now) only; no delay() anywhere.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

enum class TimerPhase : uint8_t { SET = 0, RUNNING, PAUSED, DONE };

class TimerModel {
 public:
  static constexpr uint32_t PRESETS_S[] = {10, 30, 60, 120, 180, 300, 600};
  static constexpr uint8_t PRESET_COUNT =
      sizeof(PRESETS_S) / sizeof(PRESETS_S[0]);

  void reset(uint32_t now);        // SET phase, first preset
  void nextPreset(uint32_t now);   // SET: cycle the duration preset
  void prevPreset(uint32_t now);   // SET: previous preset (gyro UP; wraps)
  void start(uint32_t now);        // SET -> RUNNING
  void pause(uint32_t now);        // RUNNING -> PAUSED
  void resume(uint32_t now);       // PAUSED -> RUNNING
  void resetToSet();               // RUNNING/PAUSED -> SET; DONE ack -> SET

  // Advance the countdown (call every loop; non-blocking). When the
  // remaining time reaches zero the phase becomes DONE and the edge
  // flag justFinished() fires exactly once (drives the buzzer alert).
  void tick(uint32_t now);

  // Edge flag: true once after the countdown completes; consumed on read.
  bool justFinished();

  TimerPhase phase() const { return phase_; }
  uint8_t presetIndex() const { return preset_; }
  uint32_t remainingMs() const { return remaining_; }
  uint32_t durationMs() const { return PRESETS_S[preset_] * 1000u; }

  // "M:SS" for durations < 10 min, else "MM:SS" (into a 8-char buffer).
  void formatRemaining(char* buf, uint8_t n) const;

 private:
  TimerPhase phase_ = TimerPhase::SET;
  uint8_t preset_ = 0;
  uint32_t remaining_ = 0;
  uint32_t endAt_ = 0;
  bool finishedEdge_ = false;
};

}  // namespace os
