// ============================================================
// era_web_store.cpp — MemoryWebStore implementation (pure)
// ============================================================
#include "net/era_web_store.h"

#include <stdio.h>
#include <string.h>

namespace net {

bool MemoryWebStore::loadIdentity(WebIdentity* out) {
  if (!identityValid_) return false;
  *out = identity_;
  return true;
}

bool MemoryWebStore::saveIdentity(const WebIdentity& id) {
  identity_ = id;
  identityValid_ = true;
  return true;
}

bool MemoryWebStore::hasIdentity() { return identityValid_; }

bool MemoryWebStore::loadToken(char out[WEB_TOKEN_HEX_LEN]) {
  if (!tokenValid_) return false;
  snprintf(out, WEB_TOKEN_HEX_LEN, "%s", token_);
  return true;
}

bool MemoryWebStore::saveToken(const char token[WEB_TOKEN_HEX_LEN]) {
  snprintf(token_, sizeof(token_), "%s", token);
  tokenValid_ = true;
  return true;
}

void MemoryWebStore::clearToken() {
  token_[0] = '\0';
  tokenValid_ = false;
}

bool MemoryWebStore::loadWifi(char* ssid, size_t ssidLen, char* pass,
                              size_t passLen) {
  if (!wifiValid_) return false;
  snprintf(ssid, ssidLen, "%s", ssid_);
  snprintf(pass, passLen, "%s", pass_);
  return true;
}

bool MemoryWebStore::saveWifi(const char* ssid, const char* pass) {
  if (ssid == nullptr || ssid[0] == '\0') return false;
  if (strlen(ssid) >= WEB_SSID_MAX) return false;
  if (pass == nullptr || strlen(pass) >= WEB_PASS_MAX) return false;
  snprintf(ssid_, sizeof(ssid_), "%s", ssid);
  snprintf(pass_, sizeof(pass_), "%s", pass);
  wifiValid_ = true;
  return true;
}

bool MemoryWebStore::hasWifi() { return wifiValid_; }

void MemoryWebStore::clearWifi() {
  ssid_[0] = '\0';
  pass_[0] = '\0';
  wifiValid_ = false;
}

bool MemoryWebStore::loadConfig(uint32_t* versionOut, EraRemoteConfig* out) {
  if (!configValid_) return false;
  *versionOut = configVersion_;
  *out = config_;
  return true;
}

bool MemoryWebStore::saveConfig(uint32_t version, const EraRemoteConfig& cfg) {
  configVersion_ = version;
  config_ = cfg;
  configValid_ = true;
  return true;
}

}  // namespace net
