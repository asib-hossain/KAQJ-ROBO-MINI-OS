// ============================================================
// wifi_link.h — Wi-Fi station manager + setup portal (ESP-only)
//
// Owns the radio for the website layer:
//   - station state machine: OFF -> CONNECTING -> CONNECTED with a
//     capped reconnect backoff; credentials come from the WebStore;
//   - setup portal: a temporary soft-AP ("Era-Setup-XXXX") serving a
//     minimal non-captive form (SSID scan list, password, dashboard
//     pairing code). Started ONLY by explicit user action (Website
//     app / serial CLI), auto-stops on submit or idle timeout.
//
// The portal web server is pumped non-blockingly from the network
// task tick; no delay() anywhere.
// ============================================================
#pragma once

#include <stdint.h>

#include <WiFi.h>

#include "net/era_web_store.h"

namespace web {

enum class WifiState : uint8_t {
  OFF = 0,        // no credentials
  CONNECTING,     // station link in progress
  CONNECTED,      // station up
  PORTAL,         // setup portal active (station down)
};

class WifiLink {
 public:
  void begin(net::WebStore* store, const char* apSuffix);

  void tick(uint32_t now);

  bool up() const { return state_ == WifiState::CONNECTED; }
  bool portalActive() const { return state_ == WifiState::PORTAL; }
  const char* ssid() const { return ssid_; }
  const char* ip() const { return ip_; }
  const char* apName() const { return apName_; }
  const char* portalIp() const { return kPortalIp; }
  int rssi() const;

  bool startPortal(uint32_t now);
  void stopPortal();

  // Portal form submission handler target (set by era_web).
  void onSubmitted(void (*fn)(const char* ssid, const char* pass,
                              const char* code)) {
    submittedFn_ = fn;
  }

  // Forget stored credentials (used when repeated connects fail hard).
  void clearCredentials();

  static constexpr uint32_t PORTAL_IDLE_TIMEOUT_MS = 5u * 60u * 1000u;
  static constexpr uint32_t RECONNECT_BASE_MS = 5000;
  static constexpr uint32_t RECONNECT_MAX_MS = 2u * 60u * 1000u;

 private:
  static constexpr const char* kPortalIp = "192.168.4.1";

  void pumpServer();

  net::WebStore* store_ = nullptr;
  WifiState state_ = WifiState::OFF;
  char ssid_[33] = {0};
  char ip_[16] = {0};
  char apName_[32] = {0};  // "<model>-Setup-XXXX"
  uint32_t nextConnectAt_ = 0;
  uint32_t connectStart_ = 0;
  uint8_t failures_ = 0;
  bool connecting_ = false;
  uint32_t portalStart_ = 0;
  uint32_t portalLastActivity_ = 0;
  WiFiServer portalServer_{80};
  void (*submittedFn_)(const char*, const char*, const char*) = nullptr;
};

}  // namespace web
