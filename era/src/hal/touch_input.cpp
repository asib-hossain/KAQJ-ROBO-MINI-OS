// ============================================================
// touch_input.cpp — TTP223-style digital touch input
//
// Same electrical convention as the simulation-verified test-005/006
// sketches: digitalRead(pin) == active level means "touched".
// Gesture timing/debouncing lives in the pure TouchDecoder (host
// tested); this wrapper only samples the GPIO.
// ============================================================
#include "touch_input.h"

namespace hal {

TouchInput::TouchInput(const hw::HardwareProfile& profile)
    : p_(profile) {}

bool TouchInput::begin() {
  if (p_.touchPin < 0 || p_.touch == hw::TouchType::NONE) return false;
  pinMode(p_.touchPin, INPUT);
  decoder_.reset();
  // Initial level: keep the decoder idle; a contact present at boot
  // enters DOWN on the first poll like any other press.
  return true;
}

InputEvent TouchInput::poll(uint32_t now) {
  if (p_.touchPin < 0) return InputEvent::NONE;
  const bool level =
      digitalRead(p_.touchPin) == (int)p_.touchActiveLevel;
  return decoder_.feed(level, now);
}

}  // namespace hal
