// ============================================================
// wifi_link.cpp — Wi-Fi station manager + setup portal (ESP-only)
//
// The portal page is a tiny static HTML form. Submit lands on the
// network task; credentials are validated and saved through the
// WebStore, then the portal closes and the station link starts.
// ============================================================
#include "wifi_link.h"

#include <stdio.h>
#include <string.h>

#include <WiFi.h>

#include "os_config/device_identity.h"

namespace web {

namespace {

// --- tiny URL-encoding helpers (form bodies are application/x-www-form-urlencoded) ---
void urlDecode(char* inPlace) {
  char* o = inPlace;
  for (char* p = inPlace; *p != '\0'; p++) {
    if (*p == '+') {
      *o++ = ' ';
    } else if (*p == '%' && p[1] != '\0' && p[2] != '\0') {
      auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      int hi = hex(p[1]);
      int lo = hex(p[2]);
      if (hi >= 0 && lo >= 0) {
        *o++ = (char)((hi << 4) | lo);
        p += 2;
      } else {
        *o++ = *p;
      }
    } else {
      *o++ = *p;
    }
  }
  *o = '\0';
}

bool formField(const char* body, const char* name, char* out, size_t outLen) {
  size_t nlen = strlen(name);
  const char* p = body;
  while (p != nullptr && *p != '\0') {
    if (strncmp(p, name, nlen) == 0 && p[nlen] == '=') {
      const char* v = p + nlen + 1;
      const char* end = strchr(v, '&');
      size_t len = end != nullptr ? (size_t)(end - v) : strlen(v);
      if (len >= outLen) len = outLen - 1;
      memcpy(out, v, len);
      out[len] = '\0';
      urlDecode(out);
      return true;
    }
    p = strchr(p, '&');
    if (p != nullptr) p++;
  }
  return false;
}

const char* PORTAL_PAGE_START =
    "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
    "<!doctype html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Era setup</title></head>"
    "<body style='font-family:sans-serif;max-width:360px;margin:24px auto'>"
    "<h2>Connect Era to Wi-Fi</h2>"
    "<form method='POST' action='/save'>"
    "<p><label>Wi-Fi network<br><select name='ssid' required>";

const char* PORTAL_PAGE_MID =
    "</select></label></p>"
    "<p><label>Wi-Fi password<br>"
    "<input name='pass' type='password' maxlength='64' required></label></p>"
    "<p><label>Pairing code (from the OOFROBOT dashboard)<br>"
    "<input name='code' maxlength='6' "
    "style='text-transform:uppercase' required></label></p>"
    "<p><button style='padding:10px 20px'>Connect Era</button></p>"
    "</form></body></html>";

const char* SAVED_PAGE =
    "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
    "<!doctype html><html><body style='font-family:sans-serif'>"
    "<h2>Saved!</h2><p>Era is connecting to your Wi-Fi now.</p>"
    "<p>Once connected it will pair with your OOFROBOT account "
    "automatically. You can close this page and reconnect to your "
    "normal Wi-Fi.</p></body></html>";

}  // namespace

void WifiLink::begin(net::WebStore* store, const char* apSuffix) {
  store_ = store;
  // AP name carries the robot model name from the identity module
  // ("<model>-Setup-XXXX"); the OS itself stays brand-free.
  snprintf(apName_, sizeof(apName_), "%s-Setup-%s",
           device::instance().brand->robotModelName, apSuffix);
  WiFi.persistent(false);   // keep creds ONLY in our own NVS store
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_OFF);
  state_ = WifiState::OFF;
  ssid_[0] = '\0';
  ip_[0] = '\0';
  if (store_ != nullptr && store_->hasWifi()) {
    state_ = WifiState::CONNECTING;
    nextConnectAt_ = 0;     // connect on the first tick
  }
}

void WifiLink::clearCredentials() {
  if (store_ != nullptr) store_->clearWifi();
}

int WifiLink::rssi() const {
  return state_ == WifiState::CONNECTED ? WiFi.RSSI() : 0;
}

bool WifiLink::startPortal(uint32_t now) {
  if (state_ == WifiState::PORTAL) return true;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apName_);
  portalServer_.begin();
  portalStart_ = now;
  portalLastActivity_ = now;
  state_ = WifiState::PORTAL;
  return true;
}

void WifiLink::stopPortal() {
  portalServer_.stop();
  WiFi.softAPdisconnect(true);
  if (store_ != nullptr && store_->hasWifi()) {
    WiFi.mode(WIFI_STA);
    state_ = WifiState::CONNECTING;
    connecting_ = false;
    nextConnectAt_ = 0;
  } else {
    WiFi.mode(WIFI_OFF);
    state_ = WifiState::OFF;
  }
}

void WifiLink::tick(uint32_t now) {
  switch (state_) {
    case WifiState::OFF:
      return;

    case WifiState::PORTAL: {
      pumpServer();
      if (now - portalLastActivity_ > PORTAL_IDLE_TIMEOUT_MS) {
        stopPortal();
      }
      return;
    }

    case WifiState::CONNECTING: {
      if (connecting_) {
        if (WiFi.status() == WL_CONNECTED) {
          snprintf(ip_, sizeof(ip_), "%s",
                   WiFi.localIP().toString().c_str());
          snprintf(ssid_, sizeof(ssid_), "%s", WiFi.SSID().c_str());
          failures_ = 0;
          state_ = WifiState::CONNECTED;
          return;
        }
        if (now - connectStart_ > 20000) {  // 20 s per attempt
          connecting_ = false;
          WiFi.disconnect();
          failures_++;
          uint32_t delay = RECONNECT_BASE_MS << (failures_ > 5 ? 5 : failures_);
          if (delay > RECONNECT_MAX_MS) delay = RECONNECT_MAX_MS;
          nextConnectAt_ = now + delay;
        }
        return;
      }
      if (now < nextConnectAt_) return;
      char pass[65];
      char ssid[33];
      if (store_ == nullptr ||
          !store_->loadWifi(ssid, sizeof(ssid), pass, sizeof(pass))) {
        state_ = WifiState::OFF;
        return;
      }
      WiFi.mode(WIFI_STA);
      WiFi.begin(ssid, pass);
      connecting_ = true;
      connectStart_ = now;
      return;
    }

    case WifiState::CONNECTED: {
      if (WiFi.status() != WL_CONNECTED) {
        state_ = WifiState::CONNECTING;
        connecting_ = false;
        failures_ = 0;
        nextConnectAt_ = 0;
        ip_[0] = '\0';
        return;
      }
      return;
    }
  }
}

void WifiLink::pumpServer() {
  WiFiClient client = portalServer_.accept();
  if (!client) return;
  client.setTimeout(3000);
  // Read headers + body with a bounded cap.
  static char req[1600];
  size_t len = 0;
  uint32_t start = millis();
  while (client.connected() && len < sizeof(req) - 1 &&
         millis() - start < 4000) {
    int avail = client.available();
    if (avail > 0) {
      int n = client.read((uint8_t*)req + len,
                          (size_t)avail < sizeof(req) - 1 - len
                              ? (size_t)avail
                              : sizeof(req) - 1 - len);
      if (n <= 0) break;
      len += (size_t)n;
      req[len] = '\0';
      // Stop when the body (if any) is fully received.
      const char* sep = strstr(req, "\r\n\r\n");
      if (sep != nullptr) {
        size_t contentLen = 0;
        const char* cl = strstr(req, "Content-Length: ");
        if (cl == nullptr) cl = strstr(req, "content-length: ");
        if (cl != nullptr) contentLen = (size_t)atoi(cl + 16);
        size_t got = len - (size_t)(sep + 4 - req);
        if (got >= contentLen) break;
      }
      continue;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  req[len] = '\0';

  bool isSave = strncmp(req, "POST /save", 10) == 0;
  if (isSave) {
    const char* sep = strstr(req, "\r\n\r\n");
    if (sep != nullptr) {
      char ssid[64];
      char pass[80];
      char code[16];
      ssid[0] = pass[0] = code[0] = '\0';
      formField(sep + 4, "ssid", ssid, sizeof(ssid));
      formField(sep + 4, "pass", pass, sizeof(pass));
      formField(sep + 4, "code", code, sizeof(code));
      bool ok = ssid[0] != '\0' && pass[0] != '\0' && code[0] != '\0' &&
                store_ != nullptr && store_->saveWifi(ssid, pass);
      client.print(SAVED_PAGE);
      client.flush();
      client.stop();
      portalLastActivity_ = millis();
      if (ok && submittedFn_ != nullptr) {
        submittedFn_(ssid, pass, code);
      }
      // close + restart STA on the next tick
      portalServer_.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      state_ = WifiState::CONNECTING;
      connecting_ = false;
      nextConnectAt_ = 0;
      return;
    }
    client.print(SAVED_PAGE);
    client.flush();
    client.stop();
    return;
  }

  // GET: render the form (async scan results, if ready, are embedded).
  client.print(PORTAL_PAGE_START);
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED || n == WIFI_SCAN_RUNNING) {
    // synchronous fallback scan (runs on the net task; loop unaffected)
    WiFi.scanDelete();
    n = WiFi.scanNetworks();
  }
  for (int i = 0; i < n && i < 12; i++) {
    String s = WiFi.SSID(i);
    s.replace("'", "");
    s.replace("<", "");
    s.replace(">", "");
    if (s.length() == 0) continue;
    client.printf("<option value='%s'>%s (%d%%)</option>", s.c_str(),
                  s.c_str(),
                  constrain(WiFi.RSSI(i), -100, -50) / 5 + 100);
  }
  WiFi.scanDelete();
  client.print(PORTAL_PAGE_MID);
  client.flush();
  client.stop();
  portalLastActivity_ = millis();
}

}  // namespace web
