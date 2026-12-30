// ============================================================
// website_app.h — "Website" application (pure, host-testable)
//
// On-device window into the website connection: Wi-Fi state, pairing
// portal, sync status and the applied configuration version. The app
// is display glue only — every status value arrives via a snapshot
// struct (setSnapshot) and every action goes through the injected
// WebActions interface, so nothing here touches the radio or NVS and
// the module compiles unchanged for host tests.
//
// Gestures (pattern-mode APP screen; existing language, unchanged):
//   TAP         = flip between the Status page and the Setup page
//   MEDIUM_HOLD = page action: Status -> "check now" (force a sync),
//                 Setup -> start/stop the Wi-Fi setup portal
//   LONG_HOLD   = back (handled by the shell, untouched)
// ============================================================
#pragma once

#include <stdint.h>

#include <Adafruit_GFX.h>

#include "apps/app.h"

namespace os {

// Snapshot of web::Status (copied in loop context by the shell).
struct WebStatusSnapshot {
  bool linkUp = false;
  char ssid[33] = {0};
  char ip[16] = {0};
  bool portalActive = false;
  char portalApName[32] = {0};  // "<model>-Setup-XXXX"
  char portalIp[16] = {0};
  bool paired = false;
  bool hasConfig = false;
  uint32_t appliedConfigVersion = 0;
  char syncState[16] = {0};
  char lastError[48] = {0};
  uint32_t lastSyncAt = 0;
  uint32_t nowMs = 0;
};

// Injected actions (ESP adapter in boot_sequence; recorders in tests).
class WebActions {
 public:
  virtual ~WebActions() {}
  virtual void checkNow() = 0;
  virtual bool portalToggle() = 0;
};

class WebsiteApp : public App {
 public:
  WebsiteApp() : App() {}
  explicit WebsiteApp(WebActions* actions) : App(), actions_(actions) {}
  const char* id() const override { return "website"; }
  const char* title() const override { return "Website"; }

  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

  // Actions are injected at boot by the shell (host tests use mock
  // recorders); without them the app renders status only.
  void setActions(WebActions* actions) { actions_ = actions; }

  // Loop-context refresh (no radio access inside the app itself).
  void setSnapshot(const WebStatusSnapshot& s) { snap_ = s; }
  const WebStatusSnapshot& snapshot() const { return snap_; }
  uint8_t page() const { return page_; }

 private:
  void drawStatus(Adafruit_GFX& gfx);
  void drawSetup(Adafruit_GFX& gfx);

  WebActions* actions_ = nullptr;
  WebStatusSnapshot snap_{};
  uint8_t page_ = 0;      // 0 = status, 1 = setup
  bool flash_ = false;    // 1 Hz action confirmation blink
  uint32_t lastFlip_ = 0;
};

}  // namespace os
