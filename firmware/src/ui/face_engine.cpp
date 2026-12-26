// ============================================================
// face_engine.cpp — robot face engine state machine + protocol.
// Ported from the simulation-verified test-006 sketch (Owner-confirmed
// PASS in Wokwi): constants, mood table, animation phases and serial
// semantics preserved unchanged. Drawing: face_engine_draw.cpp.
// ============================================================
#include "ui/face_engine.h"

#include <math.h>
#include <stdlib.h>

#include "ui/face_draw.h"

namespace ui {

// width,height,top lid,inner lid,outer lid,bottom lid,left,right,heart.
const int8_t FaceEngine::MOODS[9][9] = {
    {100, 100, 0, 0, 0, 0, 100, 100, 0},
    {100, 100, 0, 0, 0, 45, 100, 100, 0},
    {100, 95, 0, 50, 0, 0, 100, 100, 0},
    {100, 90, 0, 0, 45, 0, 100, 100, 0},
    {112, 120, 0, 0, 0, 0, 100, 100, 0},
    {100, 100, 40, 0, 0, 20, 100, 100, 0},
    {100, 100, 62, 0, 0, 0, 100, 100, 0},
    {100, 100, 0, 0, 0, 0, 100, 100, 100},
    {100, 100, 0, 30, 0, 0, 75, 112, 0},
};

const uint8_t FaceEngine::SEQ_MOOD[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
const uint16_t FaceEngine::SEQ_MS[9] = {3000, 3000, 3000, 3000, 3000,
                                        3000, 3000, 3000, 3000};

FaceEngine::FaceEngine()
    : gfx_(nullptr),
      width_(128),
      height_(64),
      started_(false),
      seqI_(0),
      overrideMood_(-1),
      autoMode_(true),
      autoEmotionsEnabled_(true),
      blinking_(false),
      action_(FaceAction::NONE),
      gaze_(GazeLock::NONE),
      seqStart_(0),
      nextBlink_(0),
      blinkStart_(0),
      nextLook_(0),
      lastTick_(0),
      reactUntil_(0) {
  for (int i = 0; i < 9; i++) cur_[i] = 0;
  gx_ = gy_ = tgx_ = tgy_ = 0;
}

void FaceEngine::bind(Adafruit_GFX* gfx, uint8_t width, uint8_t height) {
  gfx_ = gfx;
  width_ = width;
  height_ = height;
}

Emotion FaceEngine::currentMood(uint32_t now) const {
  if (now < reactUntil_) return Emotion::HAPPY;
  if (action_ == FaceAction::SLEEP) return Emotion::SLEEPY;
  if (action_ == FaceAction::DANCE) return Emotion::HAPPY;
  if (!autoMode_ && overrideMood_ >= 0) return (Emotion)overrideMood_;
  if (autoMode_) {
    const uint8_t n = (uint8_t)Emotion::COUNT;
    if (n > 1 && now - seqStart_ >= (unsigned long)(SEQ_MS[seqI_] / SPEED)) {
      FaceEngine* self = const_cast<FaceEngine*>(this);
      self->seqI_ = (uint8_t)((self->seqI_ + 1) % n);
      self->seqStart_ = now;
    }
    return (Emotion)SEQ_MOOD[seqI_];
  }
  return Emotion::NEUTRAL;
}

void FaceEngine::tick(uint32_t now) {
  if (!started_ || gfx_ == nullptr) return;
  if (now - lastTick_ < 33) return;
  lastTick_ = now;

  const Emotion m = currentMood(now);

  float k = 0.22f * SPEED;
  if (k > 1) k = 1;
  for (int i = 0; i < 9; i++)
    cur_[i] += ((float)MOODS[(uint8_t)m][i] - cur_[i]) * k;

  // Gaze target: action overrides look-around (verified semantics).
  if (action_ == FaceAction::DANCE) {
    tgx_ = sinf(now * 0.009f) * 12.0f;
    tgy_ = sinf(now * 0.018f) * 5.0f;
  } else if (action_ == FaceAction::SLEEP) {
    tgx_ = 0;
    tgy_ = 3;
  } else if (gaze_ != GazeLock::NONE) {
    tgx_ = (int)gaze_ * LOOK_X;
    tgy_ = 0;
  } else if (LOOK_AROUND && now >= nextLook_) {
    if (random(0, 10) < 3) {
      tgx_ = 0;
      tgy_ = 0;
    } else {
      tgx_ = random(-LOOK_X, LOOK_X + 1);
      tgy_ = random(-LOOK_Y, LOOK_Y + 1);
    }
    nextLook_ = now + (unsigned long)(random(1200, 3500) / SPEED);
  }

  gx_ += (tgx_ - gx_) * k;
  gy_ += (tgy_ - gy_) * k;

  // Blinking (verified phases).
  float bf = 1;
  if (action_ == FaceAction::SLEEP) {
    blinking_ = false;
    bf = 0.35f;
  } else if (BLINK_MS > 0) {
    if (!blinking_ && now >= nextBlink_) {
      blinking_ = true;
      blinkStart_ = now;
    }
    if (blinking_) {
      const float ph = (now - blinkStart_) / (150.0f / SPEED);
      if (ph >= 1) {
        blinking_ = false;
        nextBlink_ = now + (unsigned long)(
                                random(BLINK_MS * 6 / 10, BLINK_MS * 14 / 10) /
                                SPEED);
      } else {
        bf = 1 - 0.9f * sinf(PI * ph);
      }
    }
  }

  // Breathing / body movement (verified semantics).
  float bob = BOB * sinf(now * 0.0025f * SPEED);
  if (action_ == FaceAction::DANCE) bob += 3.0f * sinf(now * 0.018f);
  if (action_ == FaceAction::SLEEP) bob = 1.5f * sinf(now * 0.0015f);

  gfx_->fillScreen(0);
  feDrawEyes(gfx_, width_, height_, cur_, gx_, gy_, bf, bob);
}

}  // namespace ui
