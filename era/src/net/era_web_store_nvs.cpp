// ============================================================
// era_web_store_nvs.cpp — NVS-backed WebStore (ESP-only)
//
// One Preferences namespace ("web") holds everything the website
// connection remembers: identity, device token, Wi-Fi credentials and
// the last applied configuration. Same pattern as the OS settings
// store; a broken NVS degrades to the memory store at the factory.
// ============================================================
#include <Preferences.h>

#include <stdio.h>
#include <string.h>

#include "net/era_web_store.h"
#include "ui/theme.h"

namespace net {

namespace {
constexpr const char* NS = "web";
}  // namespace

class NvsWebStore : public WebStore {
 public:
  const char* backend() const override { return "nvs"; }

  bool loadIdentity(WebIdentity* out) override {
    Preferences p;
    if (!p.begin(NS, true)) return false;
    char id[WEB_DEVICE_ID_LEN] = {0};
    char sec[WEB_SECRET_HEX_LEN] = {0};
    bool ok = p.getString("devid", id, sizeof(id)) &&
              p.getString("secret", sec, sizeof(sec));
    p.end();
    if (!ok || id[0] == '\0' || sec[0] == '\0') return false;
    snprintf(out->deviceId, sizeof(out->deviceId), "%s", id);
    snprintf(out->secret, sizeof(out->secret), "%s", sec);
    return true;
  }

  bool saveIdentity(const WebIdentity& id) override {
    Preferences p;
    if (!p.begin(NS, false)) return false;
    p.putString("devid", id.deviceId);
    p.putString("secret", id.secret);
    p.end();
    return true;
  }

  bool hasIdentity() override {
    WebIdentity tmp;
    return loadIdentity(&tmp);
  }

  bool loadToken(char out[WEB_TOKEN_HEX_LEN]) override {
    Preferences p;
    if (!p.begin(NS, true)) return false;
    bool ok = p.getString("token", out, WEB_TOKEN_HEX_LEN);
    p.end();
    return ok && out[0] != '\0';
  }

  bool saveToken(const char token[WEB_TOKEN_HEX_LEN]) override {
    Preferences p;
    if (!p.begin(NS, false)) return false;
    p.putString("token", token);
    p.end();
    return true;
  }

  void clearToken() override {
    Preferences p;
    if (!p.begin(NS, false)) return;
    p.remove("token");
    p.end();
  }

  bool loadWifi(char* ssid, size_t ssidLen, char* pass, size_t passLen) override {
    Preferences p;
    if (!p.begin(NS, true)) return false;
    bool ok = p.getString("wssid", ssid, ssidLen);
    if (ok) {
      p.getString("wpass", pass, passLen);
    }
    p.end();
    return ok && ssid[0] != '\0';
  }

  bool saveWifi(const char* ssid, const char* pass) override {
    if (ssid == nullptr || ssid[0] == '\0' || strlen(ssid) >= WEB_SSID_MAX) {
      return false;
    }
    if (pass == nullptr || strlen(pass) >= WEB_PASS_MAX) return false;
    Preferences p;
    if (!p.begin(NS, false)) return false;
    p.putString("wssid", ssid);
    p.putString("wpass", pass);
    p.end();
    return true;
  }

  bool hasWifi() override {
    char ssid[WEB_SSID_MAX];
    char pass[WEB_PASS_MAX];
    return loadWifi(ssid, sizeof(ssid), pass, sizeof(pass));
  }

  void clearWifi() override {
    Preferences p;
    if (!p.begin(NS, false)) return;
    p.remove("wssid");
    p.remove("wpass");
    p.end();
  }

  bool loadConfig(uint32_t* versionOut, EraRemoteConfig* out) override {
    Preferences p;
    if (!p.begin(NS, true)) return false;
    bool valid = p.getUChar("cfgvalid", 0) != 0;
    if (valid) {
      *versionOut = p.getULong("cfgver", 0);
      // 0.6.3: the legacy face.* emotion keys (cfgstart/cfgidle/cfgauto)
      // are no longer read — they belonged to the removed original Era
      // face engine. Stale keys in NVS are harmless and simply ignored.
      char theme[ERA_THEME_ID_MAX] = {0};
      p.getString("cfgtheme", theme, sizeof(theme));
      snprintf(out->theme, sizeof(out->theme), "%s", theme);
      const ui::Theme* t = ui::resolveTheme(out->theme);
      out->invert = t->invert;
      out->contrast = p.getUChar("cfgcontrast", ERA_CONTRAST_DEFAULT);
      // 0.5.0 face pack: the stored config carries pack state only if
      // it was saved by this firmware (or a 0.5.0-era dashboard save
      // synced to it). Older keys are absent -> facePackSet stays
      // false and applyWebConfig leaves the local selection untouched.
      if (p.isKey("cfgpackset")) {
        out->facePackSet = true;
        out->facePack.enabled = p.getUChar("cfgpacken", 0) != 0;  // legacy, ignored
        out->facePack.index = p.getUChar("cfgpackidx", 0);
        if (out->facePack.index >= ERA_FACE_PACK_COUNT) {
          out->facePack.index = 0;  // clamp: fail closed to "default"
        }
      }
    }
    p.end();
    return valid;
  }

  bool saveConfig(uint32_t version, const EraRemoteConfig& cfg) override {
    Preferences p;
    if (!p.begin(NS, false)) return false;
    p.putULong("cfgver", version);
    // 0.6.3: the legacy face.* keys are no longer written (the fields
    // are not representable anymore — single face engine).
    p.putString("cfgtheme", cfg.theme);
    p.putUChar("cfgcontrast", cfg.contrast);
    p.putUChar("cfgpackset", cfg.facePackSet ? 1 : 0);
    p.putUChar("cfgpacken", cfg.facePack.enabled ? 1 : 0);  // legacy, ignored
    p.putUChar("cfgpackidx", cfg.facePack.index);
    p.putUChar("cfgvalid", 1);
    p.end();
    return true;
  }
};

// Platform factory (mirrors createPlatformSettingsStore()).
WebStore* createWebStore() {
  static NvsWebStore nvs;
  static MemoryWebStore fallback;
  // NVS availability probe: a failing flash falls back to RAM.
  Preferences p;
  if (p.begin(NS, false)) {
    p.end();
    return &nvs;
  }
  return &fallback;
}

}  // namespace net
