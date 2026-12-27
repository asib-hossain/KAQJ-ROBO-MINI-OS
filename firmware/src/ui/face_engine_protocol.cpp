// ============================================================
// face_engine_protocol.cpp — face engine command surface.
//
// One method per serial-protocol operation (9 emotions + auto + 6
// face actions + touch reaction), with the exact verified semantics
// from tests 005/006. Runtime animation loop: face_engine.cpp.
// ============================================================
#include "ui/face_engine.h"

#include "ui/face_draw.h"

namespace ui {

namespace {
constexpr uint32_t TOUCH_REACT_MS = 2000;  // test-005 reaction window
}  // namespace

void FaceEngine::start(uint32_t now) {
  started_ = true;
  setAuto(now);
}

void FaceEngine::setEmotion(Emotion e, uint32_t now) {
  (void)now;
  action_ = FaceAction::NONE;
  gaze_ = GazeLock::NONE;
  overrideMood_ = (int8_t)e;
  autoMode_ = false;
  tgx_ = 0;
  tgy_ = 0;
}

void FaceEngine::setAuto(uint32_t now) {
  action_ = FaceAction::NONE;
  gaze_ = GazeLock::NONE;
  overrideMood_ = -1;
  autoMode_ = autoEmotionsEnabled_;
  seqI_ = 0;
  seqStart_ = now;
  tgx_ = 0;
  tgy_ = 0;
}

void FaceEngine::dance(uint32_t now) {
  (void)now;
  action_ = FaceAction::DANCE;
  autoMode_ = false;
  overrideMood_ = (int8_t)Emotion::HAPPY;
  gaze_ = GazeLock::NONE;
}

void FaceEngine::sleepAction(uint32_t now) {
  (void)now;
  action_ = FaceAction::SLEEP;
  autoMode_ = false;
  overrideMood_ = (int8_t)Emotion::SLEEPY;
  gaze_ = GazeLock::NONE;
  tgx_ = 0;
  tgy_ = 0;
}

void FaceEngine::wake(uint32_t now) {
  action_ = FaceAction::NONE;
  gaze_ = GazeLock::NONE;
  overrideMood_ = (int8_t)Emotion::NEUTRAL;
  autoMode_ = false;
  tgx_ = 0;
  tgy_ = 0;
  (void)now;
}

void FaceEngine::lookLeft() {
  action_ = FaceAction::NONE;
  gaze_ = GazeLock::LEFT;
  tgx_ = -LOOK_X;
  tgy_ = 0;
}

void FaceEngine::lookRight() {
  action_ = FaceAction::NONE;
  gaze_ = GazeLock::RIGHT;
  tgx_ = LOOK_X;
  tgy_ = 0;
}

void FaceEngine::blinkOnce(uint32_t now) {
  blinking_ = true;
  blinkStart_ = now;
  nextBlink_ = now + BLINK_MS;
}

void FaceEngine::reactHappy(uint32_t now) {
  reactUntil_ = now + TOUCH_REACT_MS;
}

}  // namespace ui
