// ============================================================
// clock_app.cpp — clock application
//
// Offline-only: soft clock seeded from build time, corrected by serial
// `time_set <unix_epoch>`. No NTP, no network dependency (M1 rule).
// ============================================================
#include "apps/clock_app.h"

#include <stdio.h>

namespace os {

void ClockApp::begin() {
  // Shell re-seeds via clock(); nothing to do here.
}

void ClockApp::update(uint32_t now, hal::InputEvent ev) {
  (void)now;
  (void)ev;
}

void ClockApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextColor(1);

  // Host builds have no Arduino millis(); the firmware draw path is
  // byte-identical, the host path just renders a deterministic time
  // (same accommodation as settings_store / audio_pwm host guards).
#ifdef ARDUINO
  const Civil c = ClockModel::civilFromEpoch(clock_.epoch(millis()));
#else
  const Civil c = ClockModel::civilFromEpoch(clock_.epoch(0));
#endif
  char time[11];
  char date[11];
  ClockModel::formatTime(c, time);
  ClockModel::formatDate(c, date);

  // Big time (2x scale) centered.
  gfx.setTextSize(2);
  int16_t x1, y1;
  uint16_t tw, th;
  gfx.getTextBounds(time, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((gfx.width() - tw) / 2, 18);
  gfx.print(time);

  // Date (1x) centered below.
  gfx.setTextSize(1);
  gfx.getTextBounds(date, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((gfx.width() - tw) / 2, 40);
  gfx.print(date);

  // Sync hint.
  gfx.setCursor(2, gfx.height() - 8);
  gfx.print("serial: time_set <unix>");
}

}  // namespace os
