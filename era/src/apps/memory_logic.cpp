// ============================================================
// memory_logic.cpp — Memory Sequence game logic
// ============================================================
#include "apps/memory_logic.h"

namespace os {

uint32_t MemoryLogic::rnd(uint32_t lo, uint32_t hi) {
  // Deterministic LCG (host-testable); hi > lo.
  lcg_ = lcg_ * 1664525u + 1013904223u;
  return lo + (lcg_ >> 8) % (hi - lo);
}

uint32_t MemoryLogic::showMsFor(uint8_t level) {
  // Playback speeds up as the level grows (floored at 400 ms).
  uint32_t ms = SHOW_MS - (uint32_t)(level - 1) * 60;
  return ms < 400 ? 400 : ms;
}

uint32_t MemoryLogic::showMs() const { return showMsFor(s_.level); }

void MemoryLogic::newSequence(uint32_t now) {
  for (uint8_t i = 0; i < s_.seqLen; i++) {
    s_.seq[i] = (MemSymbol)rnd(0, 3);
  }
  startShow(now);
}

void MemoryLogic::startShow(uint32_t now) {
  s_.showing = true;
  s_.inputPhase = false;
  s_.showIndex = 0;
  inGap_ = false;
  slotEnd_ = now + showMsFor(s_.level);
}

void MemoryLogic::reset(uint32_t now) {
  s_ = MemoryState{};
  s_.level = 1;
  s_.seqLen = START_LEN;
  newSequence(now);
}

void MemoryLogic::acceptInput(MemSymbol in, uint32_t now) {
  if (in == s_.seq[s_.inputIndex]) {
    s_.inputIndex++;
    if (s_.inputIndex >= s_.seqLen) {
      // Round completed: score up, ramp difficulty, next sequence.
      s_.score++;
      if (s_.seqLen < MAX_LEN) {
        s_.seqLen++;
        s_.level++;
      } else {
        s_.level = MAX_LEN - START_LEN + 1;  // hold the cap
      }
      s_.inputPhase = false;
      s_.showIndex = 0;
      newSequence(now);
    }
  } else {
    s_.lastWrong = true;
    s_.missed = s_.seq[s_.inputIndex];
    s_.inputPhase = false;
    s_.finished = true;
    s_.showing = false;
  }
}

void MemoryLogic::update(uint32_t now, hal::InputEvent ev) {
  if (s_.showing) {
    // Playback phase: inputs are ignored (watch only).
    if (now < slotEnd_) return;
    if (!inGap_) {
      inGap_ = true;
      slotEnd_ = now + GAP_MS;
    } else {
      s_.showIndex++;
      if (s_.showIndex >= s_.seqLen) {
        s_.showing = false;
        s_.inputPhase = true;
        s_.inputIndex = 0;
      } else {
        inGap_ = false;
        slotEnd_ = now + showMsFor(s_.level);
      }
    }
    return;
  }

  if (s_.inputPhase) {
    MemSymbol in = MemSymbol::A;
    bool isInput = true;
    switch (ev) {
      case hal::InputEvent::TAP: in = MemSymbol::A; break;
      case hal::InputEvent::MEDIUM_HOLD: in = MemSymbol::B; break;
      case hal::InputEvent::LONG_HOLD: in = MemSymbol::C; break;
      default: isInput = false; break;
    }
    if (isInput) acceptInput(in, now);
    return;
  }

  // Game over screen: TAP restarts (LONG_HOLD exits via the hub).
  if (s_.finished && ev == hal::InputEvent::TAP) {
    reset(now);
  }
}

}  // namespace os
