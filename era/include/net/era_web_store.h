// ============================================================
// era_web_store.h — website-layer persistent state (pure interface)
//
// Everything the website connection remembers on the robot: device
// identity (deviceId + secret), the device bearer token, Wi-Fi
// credentials and the last applied remote configuration.
//
// The interface is host-testable (MemoryWebStore); the ESP build binds
// it to NVS (Preferences) in era/src/net/era_web_store_nvs.cpp.
// Secrets live ONLY here (and on the website server as hashes) — never
// in logs, never in API responses, never on screen.
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "net/era_config.h"

namespace net {

constexpr size_t WEB_DEVICE_ID_LEN = 18;   // "AA:BB:CC:DD:EE:FF" + NUL
constexpr size_t WEB_SECRET_HEX_LEN = 65;  // 32 random bytes, hex + NUL
constexpr size_t WEB_TOKEN_HEX_LEN = 65;   // 32 random bytes, hex + NUL
constexpr size_t WEB_SSID_MAX = 33;        // 32 SSID bytes + NUL
constexpr size_t WEB_PASS_MAX = 65;        // 64 WPA2 bytes + NUL

struct WebIdentity {
  char deviceId[WEB_DEVICE_ID_LEN];
  char secret[WEB_SECRET_HEX_LEN];
};

class WebStore {
 public:
  virtual ~WebStore() {}

  // Identity is written once by the ESP layer (MAC-derived id + random
  // secret) and never changes afterwards.
  virtual bool loadIdentity(WebIdentity* out) = 0;
  virtual bool saveIdentity(const WebIdentity& id) = 0;
  virtual bool hasIdentity() = 0;

  // Device bearer token (set by a successful pairing; cleared when the
  // server revokes it).
  virtual bool loadToken(char out[WEB_TOKEN_HEX_LEN]) = 0;  // false = unset
  virtual bool saveToken(const char token[WEB_TOKEN_HEX_LEN]) = 0;
  virtual void clearToken() = 0;

  // Wi-Fi station credentials (portal or CLI provisioned).
  virtual bool loadWifi(char* ssid, size_t ssidLen, char* pass,
                        size_t passLen) = 0;
  virtual bool saveWifi(const char* ssid, const char* pass) = 0;
  virtual bool hasWifi() = 0;
  virtual void clearWifi() = 0;

  // Last accepted remote configuration (kept across reboots; the robot
  // boots straight into it when the network is unavailable).
  virtual bool loadConfig(uint32_t* versionOut, EraRemoteConfig* out) = 0;
  virtual bool saveConfig(uint32_t version, const EraRemoteConfig& cfg) = 0;

  // Backend tag for the boot report and `wifi` CLI output.
  virtual const char* backend() const = 0;
};

// ESP-side platform factory (never called from host tests).
WebStore* createWebStore();

// In-RAM implementation (host tests; also the NVS-failure fallback so a
// broken flash never crashes the OS).
class MemoryWebStore : public WebStore {
 public:
  bool loadIdentity(WebIdentity* out) override;
  bool saveIdentity(const WebIdentity& id) override;
  bool hasIdentity() override;
  bool loadToken(char out[WEB_TOKEN_HEX_LEN]) override;
  bool saveToken(const char token[WEB_TOKEN_HEX_LEN]) override;
  void clearToken() override;
  bool loadWifi(char* ssid, size_t ssidLen, char* pass, size_t passLen) override;
  bool saveWifi(const char* ssid, const char* pass) override;
  bool hasWifi() override;
  void clearWifi() override;
  bool loadConfig(uint32_t* versionOut, EraRemoteConfig* out) override;
  bool saveConfig(uint32_t version, const EraRemoteConfig& cfg) override;
  const char* backend() const override { return "memory"; }

 private:
  bool identityValid_ = false;
  WebIdentity identity_{};
  bool tokenValid_ = false;
  char token_[WEB_TOKEN_HEX_LEN] = {0};
  bool wifiValid_ = false;
  char ssid_[WEB_SSID_MAX] = {0};
  char pass_[WEB_PASS_MAX] = {0};
  bool configValid_ = false;
  uint32_t configVersion_ = 0;
  EraRemoteConfig config_{};
};

}  // namespace net
