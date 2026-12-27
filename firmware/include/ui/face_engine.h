// ============================================================
// face_engine.h — animated robot face engine (existing functionality)
//
// Faithful class-port of the simulation-verified face engine from
// tests 005/006 (repo baseline): same 9-emotion MOODS parameter table,
// same auto sequence, look-around / blink / breathing behaviors, same
// dance & sleep actions, same touch-happy reaction. The serial
// protocol semantics (9 emotions + 7 actions) are unchanged.
// ============================================================
#pragma once

#include <stdint.h>

#include <Adafruit_GFX.h>

#include "ui/face_types.h"

namespace ui {

constexpr uint8_t EMOTION_COUNT = 9;

class FaceEngine {
 public:
  FaceEngine();

  void bind(Adafruit_GFX* gfx, uint8_t width, uint8_t height);

  // Start = begin the automatic emotion sequence (verified behavior).
  void start(uint32_t now);
  bool started() const { return started_; }

  // ---- serial protocol surface (existing semantics) ----
  void setEmotion(Emotion e, uint32_t now);   // manual override; cancels action
  void setAuto(uint32_t now);                 // resume auto sequence
  void dance(uint32_t now);                   // happy + animated movement
  void sleepAction(uint32_t now);             // sleepy + breathing movement
  void wake(uint32_t now);                    // neutral, no action
  void lookLeft();                            // lock gaze left
  void lookRight();                           // lock gaze right
  void blinkOnce(uint32_t now);               // manual blink
  void reactHappy(uint32_t now);              // touch reaction (2000 ms)

  // Settings hook: auto sequence on/off (home screen).
  void setAutoEmotions(bool on) { autoEmotionsEnabled_ = on; }

  // Update + draw at the verified ~30 fps cadence.
  void tick(uint32_t now);

 private:
  Emotion currentMood(uint32_t now) const;

  Adafruit_GFX* gfx_;
  uint8_t width_;
  uint8_t height_;
  bool started_;

  // Verified engine constants (test-005/006 lineage).
  static constexpr int EYE_W = 36;
  static constexpr int EYE_H = 36;
  static constexpr int RADIUS = 8;
  static constexpr int GAP = 14;
  static constexpr int EYE_Y = 0;
  static constexpr bool CYCLOPS = false;
  static constexpr bool PUPIL = false;
  static constexpr int PUPIL_R = 6;
  static constexpr unsigned long BLINK_MS = 3200;
  static constexpr bool LOOK_AROUND = true;
  static constexpr int LOOK_X = 12;
  static constexpr int LOOK_Y = 4;
  static constexpr float BOB = 1.0f;
  static constexpr float SPEED = 1.0f;

  static const int8_t MOODS[9][9];
  static const uint8_t SEQ_MOOD[9];
  static const uint16_t SEQ_MS[9];

  float cur_[9];
  float gx_, gy_, tgx_, tgy_;
  uint8_t seqI_;
  int8_t overrideMood_;
  bool autoMode_;
  bool autoEmotionsEnabled_;
  bool blinking_;
  FaceAction action_;
  GazeLock gaze_;
  uint32_t seqStart_, nextBlink_, blinkStart_, nextLook_, lastTick_, reactUntil_;
};

}  // namespace ui
