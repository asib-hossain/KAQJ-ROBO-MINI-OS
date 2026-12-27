// ============================================================
// face_types.h — Face Engine shared types (pure, brand-free)
//
// Emotion/action vocabulary. The 9-emotion + 7-action serial protocol
// is the regression baseline inherited from tests 005/006 and must not
// change. These types are Arduino-free so host tests can compile them.
// ============================================================
#pragma once

#include <stdint.h>

namespace ui {

// 9 emotions (verbatim order from the verified MOODS table).
enum class Emotion : uint8_t {
  NEUTRAL = 0,
  HAPPY,
  ANGRY,
  SAD,
  SURPRISED,
  SUSPICIOUS,
  SLEEPY,
  LOVE,
  CONFUSED,
  COUNT
};

// 7 serial actions: dance, sleep, wake, look_left, look_right, blink, auto.
enum class FaceAction : uint8_t {
  NONE = 0,
  DANCE,
  SLEEP
};

enum class GazeLock : int8_t {
  NONE = 0,
  LEFT = -1,
  RIGHT = 1
};

}  // namespace ui
