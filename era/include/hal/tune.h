// ============================================================
// tune.h — non-blocking melody sequencer over AudioOutput (pure)
//
// Plays a list of notes through AudioOutput::startTone() without ever
// blocking: play() schedules, tick(now, audio) advances note by note
// as each tone window ends. A note with hz == 0 is a silent pause.
// Audio absent / begin() failed -> startTone() no-ops and the
// sequencer still walks its schedule (harmless, always ends silent).
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/audio_hal.h"

namespace hal {

struct TuneNote {
  uint16_t hz;  // 0 = silent pause
  uint16_t ms;  // duration (clamped by AudioOutput)
  // 0.7.1 mood-sound update: per-note intensity (duty-depth scaling
  // 0..100, 100 = full historical drive). Defaulted so every existing
  // table keeps its exact behavior; only mood patterns set lower
  // levels for expressive soft/strong shaping.
  uint8_t level = 100;
};

class TuneSequencer {
 public:
  // Schedule a melody (arrays are NOT copied — must stay valid until
  // the sequence finishes or stop() is called; static tables only).
  void play(const TuneNote* notes, uint8_t count);
  void stop();

  // Advance the schedule; call every loop iteration (same cadence as
  // AudioOutput::tick). Starts the next note when the previous window
  // has elapsed.
  void tick(uint32_t now, AudioOutput& audio);

  bool active() const { return active_; }
  uint8_t step() const { return idx_; }

 private:
  const TuneNote* notes_ = nullptr;
  uint8_t count_ = 0;
  uint8_t idx_ = 0;
  bool active_ = false;
  uint32_t noteEndAt_ = 0;  // 0 = start the current note immediately
};

}  // namespace hal
