// ============================================================
// website_app.cpp — "Website" application implementation (pure)
//
// Two pages rendered from the injected snapshot; actions are dispatched
// to the injected WebActions interface. No radio, no NVS, no delays.
// ============================================================
#include "apps/website_app.h"

#include "os_config/device_identity.h"

#include <stdio.h>

namespace os {

namespace {
constexpr uint8_t INVERT_TEXT = 1;  // 1-bit display: lit pixel = text
}  // namespace

void WebsiteApp::begin() {
  page_ = 0;
  flash_ = false;
  lastFlip_ = 0;
}

void WebsiteApp::update(uint32_t now, hal::InputEvent ev) {
  // 1 Hz flash for the "working" indicator line.
  if (now - lastFlip_ >= 500) {
    lastFlip_ = now;
    flash_ = !flash_;
  }
  switch (ev) {
    case hal::InputEvent::TAP:
      page_ = (uint8_t)(page_ ^ 1u);  // status <-> setup
      break;
    case hal::InputEvent::MEDIUM_HOLD:
      if (actions_ != nullptr) {
        if (page_ == 0) {
          actions_->checkNow();
        } else {
          actions_->portalToggle();
        }
      }
      break;
    default:
      break;
  }
}

void WebsiteApp::draw(Adafruit_GFX& gfx) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextSize(1);
  gfx.setTextColor(INVERT_TEXT);
  if (page_ == 0) {
    drawStatus(gfx);
  } else {
    drawSetup(gfx);
  }
}

void WebsiteApp::drawStatus(Adafruit_GFX& gfx) {
  char line[44];
  gfx.setCursor(2, 2);
  gfx.print("Website");

  gfx.setCursor(2, 13);
  if (snap_.linkUp) {
    snprintf(line, sizeof(line), "WiFi: %s", snap_.ssid);
  } else {
    snprintf(line, sizeof(line), "WiFi: off");
  }
  gfx.print(line);

  gfx.setCursor(2, 23);
  if (snap_.linkUp) {
    snprintf(line, sizeof(line), "IP: %s", snap_.ip);
    gfx.print(line);
    gfx.setCursor(2, 32);
  } else {
    gfx.setCursor(2, 32);
  }

  gfx.setCursor(2, 32);
  if (snap_.syncState[0] != '\0') {
    snprintf(line, sizeof(line), "Sync: %s", snap_.syncState);
    gfx.print(line);
  } else {
    gfx.print("Sync: idle");
  }

  gfx.setCursor(2, 42);
  if (snap_.hasConfig) {
    snprintf(line, sizeof(line), "Cfg: v%lu", (unsigned long)snap_.appliedConfigVersion);
    gfx.print(line);
  } else {
    gfx.print("Cfg: default");
  }

  // Last error (if any) or the action hint.
  gfx.setCursor(2, 52);
  if (snap_.lastError[0] != '\0') {
    snprintf(line, sizeof(line), "%.21s", snap_.lastError);
    gfx.print(line);
  } else {
    gfx.print("Hold: check now");
  }
}

void WebsiteApp::drawSetup(Adafruit_GFX& gfx) {
  char line[44];
  gfx.setCursor(2, 2);
  gfx.print("Setup");

  gfx.setCursor(2, 13);
  if (snap_.portalActive) {
    snprintf(line, sizeof(line), "AP: %s", snap_.portalApName);
    gfx.print(line);
    gfx.setCursor(2, 23);
    snprintf(line, sizeof(line), "Open %s", snap_.portalIp);
    gfx.print(line);
    gfx.setCursor(2, 33);
    gfx.print(flash_ ? "* waiting..." : "- waiting...");
  } else {
    gfx.print("Pair from dashboard:");
    gfx.setCursor(2, 23);
    gfx.print("1. Get a code (web)");
    gfx.setCursor(2, 33);
    gfx.print("2. Hold = open AP");
    gfx.setCursor(2, 43);
    snprintf(line, sizeof(line), "AP: %s",
             snap_.portalApName[0] != '\0'
                 ? snap_.portalApName
                 : device::instance().brand->robotModelName);
    gfx.print(line);
  }

  gfx.setCursor(2, 53);
  if (snap_.paired) {
    gfx.print("Paired");
  } else {
    gfx.print("Not paired yet");
  }
}

}  // namespace os
