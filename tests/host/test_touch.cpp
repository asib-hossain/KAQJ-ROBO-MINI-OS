// ============================================================
// test_touch.cpp — pure touch-gesture decoder (host build)
//
// Covers the one-touch interaction contract: debounce on both edges,
// PRESS on contact, TAP on release before 600 ms, one-shot HOLD after
// 600 ms (classic mode), the pattern-mode gesture language (TAP /
// MEDIUM_HOLD / LONG_HOLD classified on release), and chatter
// immunity. Includes the timing threshold edge cases.
// ============================================================
#include "hal/touch_decoder.h"

#include "test_main.h"

using hal::InputEvent;
using hal::TouchDecoder;

void run_touch_tests() {
  // ---- 1. simple tap: press 100..180 ms -> PRESS + exactly one TAP ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 100) == InputEvent::PRESS);  // instant contact event
    CHECK(d.feed(true, 150) == InputEvent::NONE);
    CHECK(d.contactActive());
    CHECK(d.feed(false, 180) == InputEvent::NONE);  // release starts debounce
    CHECK(!d.contactActive());
    CHECK(d.feed(false, 205) == InputEvent::NONE);  // inside debounce window
    CHECK(d.feed(false, 211) == InputEvent::TAP);   // 30 ms after the drop
    CHECK(!d.pressed());
    CHECK(d.feed(false, 400) == InputEvent::NONE);
  }

  // ---- 2. glitch press (< 30 ms) is debounced away (no TAP) ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 1000) == InputEvent::PRESS);
    CHECK(d.feed(false, 1010) == InputEvent::NONE);  // 10 ms contact
    CHECK(d.feed(false, 1041) == InputEvent::NONE);  // confirmed: no TAP
  }

  // ---- 2b. bounce during a press does not split or restart it ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 2000) == InputEvent::PRESS);
    CHECK(d.feed(false, 2010) == InputEvent::NONE);  // momentary dip
    CHECK(d.feed(true, 2020) == InputEvent::NONE);   // resumes: same press
    CHECK(d.feed(true, 2300) == InputEvent::NONE);
    CHECK(d.feed(false, 2400) == InputEvent::NONE);
    CHECK(d.feed(false, 2431) == InputEvent::TAP);   // one tap (400 ms)
  }

  // ---- 3. classic: long press fires HOLD exactly once at 600 ms ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(true, 590) == InputEvent::NONE);
    CHECK(d.feed(true, 600) == InputEvent::HOLD);
    CHECK(d.feed(true, 700) == InputEvent::NONE);   // no repeat
    CHECK(d.feed(true, 1200) == InputEvent::NONE);  // still no repeat
    CHECK(d.feed(false, 1300) == InputEvent::NONE);
    CHECK(d.feed(false, 1331) == InputEvent::NONE); // no TAP after HOLD
  }

  // ---- 4. mid-hold glitch never splits the press (no double HOLD) ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(true, 600) == InputEvent::HOLD);
    CHECK(d.feed(false, 650) == InputEvent::NONE);  // 10 ms sensor glitch
    CHECK(d.feed(true, 660) == InputEvent::NONE);   // bounce back: same press
    CHECK(d.feed(true, 900) == InputEvent::NONE);
    CHECK(d.feed(true, 1300) == InputEvent::NONE);  // STILL one HOLD total
    CHECK(d.feed(false, 1400) == InputEvent::NONE);
    CHECK(d.feed(false, 1431) == InputEvent::NONE);
  }

  // ---- 5. release chatter does not create a second press ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 100) == InputEvent::PRESS);
    CHECK(d.feed(false, 200) == InputEvent::NONE);
    CHECK(d.feed(false, 231) == InputEvent::TAP);
    CHECK(d.feed(true, 235) == InputEvent::NONE);   // chatter < 30 ms after
    CHECK(d.feed(false, 250) == InputEvent::NONE);  // ignored, stays idle
    CHECK(d.feed(true, 300) == InputEvent::PRESS);  // real second press
    CHECK(d.feed(false, 400) == InputEvent::NONE);
    CHECK(d.feed(false, 431) == InputEvent::TAP);   // clean second tap
  }

  // ---- 6. boundary: 600 ms contact -> HOLD wins, not TAP ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(true, 599) == InputEvent::NONE);
    CHECK(d.feed(false, 600) == InputEvent::NONE);   // drop at the boundary
    CHECK(d.feed(false, 631) == InputEvent::NONE);   // duration 600: no TAP
  }

  // ---- 7. long real-world sequence: tap tap hold ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 500) == InputEvent::PRESS);
    CHECK(d.feed(false, 560) == InputEvent::NONE);
    CHECK(d.feed(false, 591) == InputEvent::TAP);
    CHECK(d.feed(true, 700) == InputEvent::PRESS);
    CHECK(d.feed(false, 760) == InputEvent::NONE);
    CHECK(d.feed(false, 791) == InputEvent::TAP);
    CHECK(d.feed(true, 900) == InputEvent::PRESS);
    CHECK(d.feed(true, 1500) == InputEvent::HOLD);   // one selection
    CHECK(d.feed(true, 2000) == InputEvent::NONE);
    CHECK(d.feed(false, 2100) == InputEvent::NONE);
    CHECK(d.feed(false, 2131) == InputEvent::NONE);
  }

  // ---- 8. reset returns to idle cleanly ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    d.reset();
    CHECK(!d.pressed());
    CHECK(d.feed(true, 50) == InputEvent::PRESS);
    CHECK(d.feed(true, 650) == InputEvent::HOLD);  // fresh full press
  }

  // ================= pattern mode (app screens) =================
  // ---- 9. short tap -> TAP on release ----
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.patternMode());
    CHECK(d.feed(true, 1000) == InputEvent::PRESS);
    CHECK(d.feed(true, 1500) == InputEvent::NONE);   // nothing while down
    CHECK(d.feed(false, 1550) == InputEvent::NONE);  // release debounce
    CHECK(d.feed(false, 1581) == InputEvent::TAP);   // 550 ms -> TAP
  }

  // ---- 10. medium hold boundary: 599 tap / 600..1199 medium ----
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 599) == InputEvent::NONE);
    CHECK(d.feed(false, 630) == InputEvent::TAP);    // 599 ms -> still TAP
  }
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 600) == InputEvent::NONE);
    CHECK(d.feed(false, 631) == InputEvent::MEDIUM_HOLD);  // 600 ms
  }
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 1199) == InputEvent::NONE);
    CHECK(d.feed(false, 1230) == InputEvent::MEDIUM_HOLD);  // 1199 ms
  }

  // ---- 11. long hold boundary: 1200 ms -> LONG_HOLD ----
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(true, 1500) == InputEvent::NONE);   // no while-down event
    CHECK(d.feed(false, 2000) == InputEvent::NONE);
    CHECK(d.feed(false, 2031) == InputEvent::LONG_HOLD);  // 2000 ms
  }
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 1200) == InputEvent::NONE);
    CHECK(d.feed(false, 1231) == InputEvent::LONG_HOLD);  // 1200 ms exact
  }

  // ---- 12. pattern mode: bounce mid-press does not split gestures ----
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 700) == InputEvent::NONE);   // dip inside debounce
    CHECK(d.feed(true, 710) == InputEvent::NONE);    // same press continues
    CHECK(d.feed(true, 1600) == InputEvent::NONE);
    CHECK(d.feed(false, 1700) == InputEvent::NONE);
    CHECK(d.feed(false, 1731) == InputEvent::LONG_HOLD);  // full 1700 ms
  }

  // ---- 13. pattern mode: release chatter still guarded ----
  {
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 100) == InputEvent::PRESS);
    CHECK(d.feed(false, 200) == InputEvent::NONE);
    CHECK(d.feed(false, 231) == InputEvent::TAP);
    CHECK(d.feed(true, 245) == InputEvent::NONE);    // chatter ignored
    CHECK(d.feed(false, 260) == InputEvent::NONE);
    CHECK(d.feed(true, 300) == InputEvent::PRESS);
    CHECK(d.feed(false, 1000) == InputEvent::NONE);
    CHECK(d.feed(false, 1031) == InputEvent::MEDIUM_HOLD);  // 700 ms
  }

  // ---- 14. mode switch mid-press is safe (classified at release) ----
  {
    TouchDecoder d;
    CHECK(d.feed(true, 0) == InputEvent::PRESS);   // classic: no fire yet
    d.setPatternMode(true);                        // app screen entered
    CHECK(d.feed(true, 900) == InputEvent::NONE);  // pattern: no HOLD at 600
    CHECK(d.feed(false, 1000) == InputEvent::NONE);
    CHECK(d.feed(false, 1031) == InputEvent::MEDIUM_HOLD);  // 1000 ms
  }

  // ---- 15. contact accessors track the live press ----
  {
    TouchDecoder d;
    CHECK(!d.contactActive());
    d.feed(true, 10);
    CHECK(d.contactActive());
    CHECK(d.contactStartMs() == 10);
    d.feed(false, 40);
    CHECK(!d.contactActive());
    d.reset();
    CHECK(!d.contactActive());
  }

  // ---- 16. lastGestureMs reports the classified contact time (0.3.1) ----
  {
    TouchDecoder d;
    // No gesture yet: zero.
    CHECK(d.lastGestureMs() == 0);
    // Classic tap 100..180 ms: duration 80.
    CHECK(d.feed(true, 100) == InputEvent::PRESS);
    CHECK(d.feed(false, 180) == InputEvent::NONE);
    CHECK(d.feed(false, 211) == InputEvent::TAP);
    CHECK(d.lastGestureMs() == 80);
    // A press with a mid-press bounce reports the FULL duration.
    CHECK(d.feed(true, 1000) == InputEvent::PRESS);
    CHECK(d.feed(false, 1010) == InputEvent::NONE);  // glitch dip
    CHECK(d.feed(true, 1020) == InputEvent::NONE);
    CHECK(d.feed(false, 1400) == InputEvent::NONE);
    CHECK(d.feed(false, 1431) == InputEvent::TAP);   // 400 ms press
    CHECK(d.lastGestureMs() == 400);
  }
  {
    // Pattern mode: MEDIUM/LONG report their durations too.
    TouchDecoder d;
    d.setPatternMode(true);
    CHECK(d.feed(true, 0) == InputEvent::PRESS);
    CHECK(d.feed(false, 2000) == InputEvent::NONE);
    CHECK(d.feed(false, 2031) == InputEvent::LONG_HOLD);
    CHECK(d.lastGestureMs() == 2000);
    CHECK(d.feed(true, 3000) == InputEvent::PRESS);
    CHECK(d.feed(false, 3600) == InputEvent::NONE);
    CHECK(d.feed(false, 3631) == InputEvent::MEDIUM_HOLD);
    CHECK(d.lastGestureMs() == 600);
    // A glitch (< DEBOUNCE_MS) never overwrites the last duration.
    CHECK(d.feed(true, 5000) == InputEvent::PRESS);
    CHECK(d.feed(false, 5010) == InputEvent::NONE);
    CHECK(d.feed(false, 5041) == InputEvent::NONE);
    CHECK(d.lastGestureMs() == 600);
  }
}
