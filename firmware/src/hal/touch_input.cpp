// ============================================================
// touch_input.cpp — TTP223-style digital touch input
//
// Same electrical convention as the simulation-verified test-005/006
// sketches: digitalRead(pin) == active level means "touched".
// Debounced; TAP on release before TAP_MS, HOLD once after HOLD_MS.
// ============================================================
#include "touch_input.h"

namespace hal {

namespace {
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t TAP_MS = 600;   // shorter than this on release = TAP
constexpr uint32_t HOLD_MS = 600;  // longer than this while down = HOLD
}  // namespace

TouchInput::TouchInput(const hw::HardwareProfile& profile)
    : p_(profile),
      pressed_(false),
      holdFired_(false),
      pressStart_(0) {}

bool TouchInput::begin() {
  if (p_.touchPin < 0 || p_.touch == hw::TouchType::NONE) return false;
  pinMode(p_.touchPin, INPUT);
  pressed_ = (digitalRead(p_.touchPin) == (int)p_.touchActiveLevel);
  holdFired_ = false;
  return true;
}

InputEvent TouchInput::poll(uint32_t now) {
  if (p_.touchPin < 0) return InputEvent::NONE;

  const bool level =
      digitalRead(p_.touchPin) == (int)p_.touchActiveLevel;

  if (level && !pressed_) {
    pressed_ = true;
    holdFired_ = false;
    pressStart_ = now;
    return InputEvent::NONE;  // press start; event decided later
  }

  if (level && pressed_ && !holdFired_ &&
      now - pressStart_ >= HOLD_MS) {
    holdFired_ = true;
    return InputEvent::HOLD;
  }

  if (!level && pressed_) {
    pressed_ = false;
    if (!holdFired_ && now - pressStart_ >= DEBOUNCE_MS &&
        now - pressStart_ < TAP_MS) {
      return InputEvent::TAP;
    }
  }

  return InputEvent::NONE;
}

}  // namespace hal
