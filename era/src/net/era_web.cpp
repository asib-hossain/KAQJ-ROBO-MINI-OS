// ============================================================
// era_web.cpp — website connection orchestrator (ESP-only)
//
// Owns the single WebStore / transport / sync instances and the
// network task. Remote configs arrive on the task and are handed to
// the OS loop through a critical-section slot; service() drains the
// slot in loop context and applies them via shell_rt::applyWebConfig.
// ============================================================
#include "net/era_web.h"

#include <esp_random.h>
#include <stdio.h>
#include <string.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "net/era_https.h"
#include "net/era_sync.h"
#include "os_config/device_identity.h"
#include "os_core/os_constants.h"
#include "os_core/shell.h"
#include "wifi_link.h"

namespace web {

namespace {

constexpr uint32_t NET_TASK_PERIOD_MS = 20;
constexpr size_t NET_TASK_STACK = 8192;
constexpr UBaseType_t NET_TASK_PRIORITY = 1;  // same as the OS loop task

HttpsTransport* transport = nullptr;
net::EraSync* sync = nullptr;
net::WebStore* store = nullptr;
WifiLink* wifi = nullptr;
TaskHandle_t taskHandle = nullptr;

// ---- loop <-> task config handoff ----
portMUX_TYPE cfgMux = portMUX_INITIALIZER_UNLOCKED;
net::EraRemoteConfig pendingCfg;
uint32_t pendingVersion = 0;
volatile bool pendingFlag = false;

// ---- 0.6.3: the startup-face dwell is GONE with the old engine ----
// The Dasai Mochi Default expression IS the startup face; a received
// config applies the theme/contrast/pack selection directly.

// ---- web action adapter for the WebsiteApp ----
class AppActions : public os::WebActions {
 public:
  void checkNow() override { web::checkNow(); }
  bool portalToggle() override {
    if (wifi != nullptr && wifi->portalActive()) {
      wifi->stopPortal();
      return false;
    }
    return web::portalStart();
  }
};
AppActions appActionsInstance;

void onPortalSubmitted(const char* ssid, const char* pass, const char* code) {
  // Called on the task after the portal saved credentials: submit the
  // pairing code (EraSync stores it and pairs at the next tick once
  // the station link is up).
  sync->startPairing(code, millis());
}

class TaskSink : public net::ConfigSink {
 public:
  void onConfigAccepted(uint32_t version, const net::EraRemoteConfig& cfg) override {
    portENTER_CRITICAL(&cfgMux);
    pendingCfg = cfg;
    pendingVersion = version;
    pendingFlag = true;
    portEXIT_CRITICAL(&cfgMux);
  }
  void onConfigRejected(const char* reason) override {
    (void)reason;  // surfaced via status().lastError
  }
};
TaskSink sinkInstance;

[[noreturn]] void netTaskLoop(void*) {
  for (;;) {
    const uint32_t now = millis();
    wifi->tick(now);
    sync->setLinkUp(wifi->up());
    sync->tick(now);
    vTaskDelay(pdMS_TO_TICKS(NET_TASK_PERIOD_MS));
  }
}

void generateSecret(char out[net::WEB_SECRET_HEX_LEN]) {
  static const char* kHexDigits = "0123456789abcdef";
  uint8_t raw[32];
  esp_fill_random(raw, sizeof(raw));
  for (int i = 0; i < 32; i++) {
    out[i * 2] = kHexDigits[(raw[i] >> 4) & 0xF];
    out[i * 2 + 1] = kHexDigits[raw[i] & 0xF];
  }
  out[64] = '\0';
}

void applyStartupConfig(uint32_t now) {
  uint32_t version = 0;
  net::EraRemoteConfig cfg;
  if (store->loadConfig(&version, &cfg)) {
    // 0.6.3: theme/contrast/pack selection only. The legacy face.
    // startup-emotion greeting belonged to the removed original Era
    // face engine; the Dasai Mochi Default face is the startup face.
    shell_rt::applyWebConfig(cfg, now);
  }
}

const char* stateName(net::SyncState s) {
  using net::SyncState;
  switch (s) {
    case SyncState::OFF: return "off";
    case SyncState::NEEDS_WIFI: return "no-wifi";
    case SyncState::NEEDS_PAIRING: return "needs-code";
    case SyncState::PAIRING: return "pairing";
    case SyncState::ONLINE: return "ok";
    case SyncState::SYNCING: return "syncing";
    case SyncState::BACKOFF: return "retrying";
  }
  return "unknown";
}

}  // namespace

net::WebStore* createStore() {
  static bool created = false;
  static net::WebStore* instance = nullptr;
  if (!created) {
    created = true;
    instance = net::createWebStore();
  }
  return instance;
}

void begin() {
  store = createStore();
  if (store == nullptr) return;

  // ---- identity provisioning (once per robot, NVS-persisted) ----
  if (!store->hasIdentity()) {
    net::WebIdentity id{};
    snprintf(id.deviceId, sizeof(id.deviceId), "%s",
             device::instance().deviceId);
    generateSecret(id.secret);
    store->saveIdentity(id);
  }

  transport = new HttpsTransport();
  sync = new net::EraSync(transport, store, &sinkInstance, nullptr,
                          os::FIRMWARE_VERSION);
  wifi = new WifiLink();
  // AP name suffix: last four hex digits of the MAC-derived id
  // (MAC suffix) so robots are distinguishable.
  const char* did = device::instance().deviceId;
  char suffix[5] = {did[12], did[13], did[15], did[16], '\0'};
  wifi->begin(store, suffix);
  wifi->onSubmitted(&onPortalSubmitted);

  applyStartupConfig(millis());
  sync->begin(millis());
  sync->setUserActive(millis());  // boot touch: defer the first sync a bit

  xTaskCreate(netTaskLoop, "era-web", NET_TASK_STACK, nullptr,
              NET_TASK_PRIORITY, &taskHandle);
}

void service(uint32_t now) {
  // ---- drain a pending remote config (apply in loop context) ----
  net::EraRemoteConfig cfg;
  uint32_t version = 0;
  bool has = false;
  portENTER_CRITICAL(&cfgMux);
  if (pendingFlag) {
    cfg = pendingCfg;
    version = pendingVersion;
    pendingFlag = false;
    has = true;
  }
  portEXIT_CRITICAL(&cfgMux);
  if (has) {
    shell_rt::applyWebConfig(cfg, now);
  }
  // 0.6.3: no startup-face auto-resume machinery (removed with the
  // original Era face engine; the pack runs continuously).
}

void noteUserActivity(uint32_t now) {
  if (sync != nullptr) sync->setUserActive(now);
}

bool portalStart() {
  if (wifi == nullptr) return false;
  return wifi->startPortal(millis());
}

void portalStop() {
  if (wifi != nullptr) wifi->stopPortal();
}

void checkNow() {
  if (sync != nullptr) sync->requestCheckNow(millis());
}

void portalSubmitted(const char* ssid, const char* pass, const char* code) {
  (void)ssid;
  (void)pass;
  onPortalSubmitted(ssid, pass, code);
}

void getStatus(Status* out) {
  if (out == nullptr) return;
  *out = Status{};
  if (wifi != nullptr) {
    out->linkUp = wifi->up();
    snprintf(out->ssid, sizeof(out->ssid), "%s", wifi->ssid());
    snprintf(out->ip, sizeof(out->ip), "%s", wifi->ip());
    out->rssi = wifi->rssi();
    out->portalActive = wifi->portalActive();
    snprintf(out->portalApName, sizeof(out->portalApName), "%s",
             wifi->apName());
    snprintf(out->portalIp, sizeof(out->portalIp), "%s", wifi->portalIp());
  }
  if (sync != nullptr) {
    const net::SyncStatus& st = sync->status();
    out->paired = st.paired;
    out->appliedConfigVersion = st.appliedConfigVersion;
    snprintf(out->syncState, sizeof(out->syncState), "%s", stateName(st.state));
    snprintf(out->lastError, sizeof(out->lastError), "%s",
             st.lastError[0] != '\0' ? st.lastError : "");
    out->lastSyncAt = st.lastSyncAt;
  }
  if (store != nullptr) {
    uint32_t v = 0;
    net::EraRemoteConfig cfg;
    out->hasConfig = store->loadConfig(&v, &cfg);
    snprintf(out->backend, sizeof(out->backend), "%s", store->backend());
  }
}

void cliReport(void (*printLine)(const char* line, void* ctx), void* ctx) {
  if (printLine == nullptr || store == nullptr) return;
  Status st;
  getStatus(&st);
  char buf[96];
  auto out = [&](const char* line) { printLine(line, ctx); };
  snprintf(buf, sizeof(buf), "[web] backend: %s", st.backend);
  out(buf);
  if (st.portalActive) {
    snprintf(buf, sizeof(buf), "[web] portal: %s -> %s", st.portalApName,
             st.portalIp);
    out(buf);
  }
  if (st.linkUp) {
    snprintf(buf, sizeof(buf), "[web] wifi: %s (%d dBm) ip %s", st.ssid,
             st.rssi, st.ip);
  } else {
    snprintf(buf, sizeof(buf), "[web] wifi: off (%s)", st.ssid);
  }
  out(buf);
  snprintf(buf, sizeof(buf), "[web] sync: %s%s%s", st.syncState,
           st.paired ? " paired" : "", st.lastError[0] != '\0' ? st.lastError : "");
  out(buf);
  uint32_t v = 0;
  net::EraRemoteConfig cfg;
  if (store->loadConfig(&v, &cfg)) {
    snprintf(buf, sizeof(buf),
             "[web] cfg: v%lu theme=%s contrast=%u face-pack=%s",
             (unsigned long)v, cfg.theme, cfg.contrast,
             net::ERA_FACE_PACK_NAMES[cfg.facePack.index]);
    out(buf);
  } else {
    out("[web] cfg: none (website defaults in use)");
  }
}

// ---- actions adapter export for the WebsiteApp wiring ----
os::WebActions* appActions() { return &appActionsInstance; }

}  // namespace web
