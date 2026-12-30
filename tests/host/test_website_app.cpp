// ============================================================
// test_website_app.cpp — WebsiteApp page logic + action dispatch
//
// Pure app: TAP flips Status/Setup pages, MEDIUM_HOLD dispatches to
// the injected WebActions (check-now on status, portal toggle on
// setup), other gestures are ignored, and drawing writes into the
// stub framebuffer without touching the radio.
// ============================================================
#include "apps/website_app.h"

#include "test_main.h"

using namespace os;

namespace {

struct RecordingActions : public WebActions {
  int checks = 0;
  int portalToggles = 0;
  bool portalResult = true;
  void checkNow() override { checks++; }
  bool portalToggle() override {
    portalToggles++;
    return portalResult;
  }
};

WebStatusSnapshot sampleSnapshot() {
  WebStatusSnapshot s;
  s.linkUp = true;
  snprintf(s.ssid, sizeof(s.ssid), "home-wifi");
  snprintf(s.ip, sizeof(s.ip), "192.168.1.42");
  s.portalActive = false;
  snprintf(s.portalApName, sizeof(s.portalApName), "Era-Setup-EEFF");
  snprintf(s.portalIp, sizeof(s.portalIp), "192.168.4.1");
  s.paired = true;
  s.hasConfig = true;
  s.appliedConfigVersion = 7;
  snprintf(s.syncState, sizeof(s.syncState), "ok");
  s.lastSyncAt = 60000;
  s.nowMs = 65000;
  return s;
}

}  // namespace

void run_website_app_tests() {
  RecordingActions actions;
  WebsiteApp app(&actions);
  app.begin();
  CHECK(app.page() == 0);
  app.update(1000, hal::InputEvent::NONE);
  CHECK(app.page() == 0);

  // TAP flips pages, wrapping both ways
  app.update(1100, hal::InputEvent::TAP);
  CHECK(app.page() == 1);
  app.update(1200, hal::InputEvent::TAP);
  CHECK(app.page() == 0);

  // MEDIUM_HOLD on the status page = check now
  app.update(1300, hal::InputEvent::MEDIUM_HOLD);
  CHECK(actions.checks == 1);
  CHECK(actions.portalToggles == 0);

  // MEDIUM_HOLD on the setup page = portal toggle
  app.update(1400, hal::InputEvent::TAP);
  app.update(1500, hal::InputEvent::MEDIUM_HOLD);
  CHECK(actions.checks == 1);
  CHECK(actions.portalToggles == 1);

  // Other gestures never dispatch anything
  app.update(1600, hal::InputEvent::HOLD);
  app.update(1700, hal::InputEvent::PRESS);
  app.update(1800, hal::InputEvent::NONE);
  CHECK(actions.checks == 1);
  CHECK(actions.portalToggles == 1);

  // Snapshot round-trip
  const WebStatusSnapshot snap = sampleSnapshot();
  app.setSnapshot(snap);
  CHECK(app.snapshot().linkUp);
  CHECK(strcmp(app.snapshot().ssid, "home-wifi") == 0);
  CHECK(app.snapshot().appliedConfigVersion == 7);

  // Draw both pages into the stub framebuffer (never crashes, and the
  // app stays non-blocking: begin/update/draw return immediately).
  Adafruit_GFX gfx(128, 64);  // gfx-stub harness framebuffer
  app.update(1900, hal::InputEvent::NONE);  // page 1 (setup)
  app.draw(gfx);
  app.update(2000, hal::InputEvent::TAP);  // page 0 (status)
  app.draw(gfx);

  // No actions configured (null): gestures render without dispatching
  WebsiteApp bare;
  bare.begin();
  bare.update(2100, hal::InputEvent::MEDIUM_HOLD);  // must not crash
  CHECK(bare.page() == 0);
}
