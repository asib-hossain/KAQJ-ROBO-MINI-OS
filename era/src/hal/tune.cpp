// ============================================================
// tune.cpp — non-blocking melody sequencer
// ============================================================
#include "hal/tune.h"

namespace hal {

void TuneSequencer::play(const TuneNote* notes, uint8_t count) {
  notes_ = notes;
  count_ = count;
  idx_ = 0;
  active_ = (notes != nullptr && count > 0);
  noteEndAt_ = 0;  // first tick starts note 0 immediately
}

void TuneSequencer::stop() {
  active_ = false;
  idx_ = 0;
  noteEndAt_ = 0;
}

void TuneSequencer::tick(uint32_t now, AudioOutput& audio) {
  if (!active_) return;
  if (now < noteEndAt_) return;  // current note still sounding/pausing

  if (noteEndAt_ != 0) {
    // The previous note finished: advance (or finish).
    idx_++;
    if (idx_ >= count_) {
      stop();
      return;
    }
  }

  const TuneNote& n = notes_[idx_];
  if (n.hz != 0) {
    audio.startTone(n.hz, n.ms, now, n.level);
  }
  noteEndAt_ = now + n.ms;
}

}  // namespace hal
