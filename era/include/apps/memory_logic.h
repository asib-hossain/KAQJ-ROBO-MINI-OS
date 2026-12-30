// ============================================================
// memory_logic.h — Memory Sequence game logic (pure, host-testable)
//
// One-sensor memory game: the sequence is shown as on-screen symbols
// (and distinct tones, driven by the hub); the player repeats it with
// timed touch patterns:
//   Symbol A = short tap          (< 600 ms)
//   Symbol B = medium hold        (600..1200 ms)
//   Symbol C = long hold          (>= 1200 ms)
// Difficulty ramps: the sequence grows by one symbol per completed
// round (3 -> 8) and playback gets faster. Correct input advances with
// feedback; a wrong input ends the round. TAP restarts after game over;
// LONG_HOLD exits (handled by the hub).
// Deterministic LCG so host tests are repeatable.
// ============================================================
#pragma once

#include <stdint.h>

#include "hal/input_hal.h"

namespace os {

enum class MemSymbol : uint8_t { A = 0, B, C };

struct MemoryState {
  bool showing;     // playback phase (watch the sequence)
  bool inputPhase;  // repeat phase
  bool finished;    // game over (wrong input)
  uint8_t level;    // 1-based; sequence length = level + 2
  uint8_t seqLen;
  uint8_t showIndex;   // symbol index being displayed (playback)
  uint8_t inputIndex;  // next expected input position
  uint8_t score;       // completed rounds
  bool lastWrong;      // result screen shows the missed symbol
  MemSymbol missed;
  MemSymbol seq[10];   // current sequence (MAX_LEN = 8, padded)
};

class MemoryLogic {
 public:
  static constexpr uint8_t START_LEN = 3;
  static constexpr uint8_t MAX_LEN = 8;
  static constexpr uint32_t SHOW_MS = 700;   // per symbol at level 1
  static constexpr uint32_t GAP_MS = 250;
  static constexpr uint32_t SEED = 777;

  const MemoryState& state() const { return s_; }

  // Symbol currently shown during playback (valid only while showing).
  MemSymbol currentSymbol() const { return s_.seq[s_.showIndex]; }
  // Milliseconds per symbol at the current level (playback speed).
  uint32_t showMs() const;
  // Milliseconds left of the current playback slot (for tests / UI).
  uint32_t slotRemaining(uint32_t now) const {
    return slotEnd_ > now ? slotEnd_ - now : 0;
  }

  void reset(uint32_t now);  // fresh game: level 1, new sequence

  // TAP / MEDIUM_HOLD / LONG_HOLD = symbols A/B/C during input phase;
  // TAP restarts after game over.
  void update(uint32_t now, hal::InputEvent ev);

 private:
  uint32_t rnd(uint32_t lo, uint32_t hi);  // [lo, hi)
  void newSequence(uint32_t now);
  void startShow(uint32_t now);
  static uint32_t showMsFor(uint8_t level);
  void acceptInput(MemSymbol in, uint32_t now);
  MemoryState s_{};
  uint32_t slotEnd_ = 0;   // end of the current playback slot
  bool inGap_ = false;     // current slot is the inter-symbol gap
  uint32_t lcg_ = SEED;
};

}  // namespace os
