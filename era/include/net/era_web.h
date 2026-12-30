// ============================================================
// era_web.h — website connection layer (ESP-side glue API)
//
// Connects Era to the OOFROBOT website over Wi-Fi: provisioning,
// AP setup portal, background HTTPS sync, config handoff to the OS
// loop. The header is Arduino-free so OS modules can include it; the
// implementation is ESP-only and never compiled for host tests.
//
// Threading model (single-core ESP32-C3):
//   - a background task (priority 1, same as the OS loop task) runs
//     the Wi-Fi link + sync state machines; the time-slicer keeps the
//     OS loop responsive, syncs defer while the user is interacting;
//   - all shell mutation (face/theme/contrast) happens in loop
//     context via service(), fed from a critical-section handoff.
// ============================================================
#pragma once

#include <stdint.h>

#include "net/era_config.h"
#include "net/era_web_store.h"

namespace web {

// Compile-time API endpoint (production origin). The host can be
// overridden at runtime for local testing via the serial CLI.
constexpr const char* ERA_API_DEFAULT_HOST = "oofrobot.vercel.app";
constexpr uint16_t ERA_API_DEFAULT_PORT = 443;
constexpr bool ERA_API_USE_TLS = true;

// ESP-only NVS-backed store factory (memory fallback on NVS failure).
net::WebStore* createStore();

// 0.6.3: STARTUP_FACE_MS was removed with the original Era face
// engine — the Dasai Mochi Default face is the startup face and runs
// continuously (no auto-sequence to resume).

struct Status {
  bool linkUp = false;
  char ssid[33] = {0};
  int rssi = 0;
  char ip[16] = {0};
  bool portalActive = false;
  char portalApName[32] = {0};
  char portalIp[16] = {0};
  bool paired = false;
  bool hasConfig = false;
  uint32_t appliedConfigVersion = 0;
  char syncState[16] = {0};
  char lastError[48] = {0};
  uint32_t lastSyncAt = 0;   // millis() of last successful sync
  char backend[8] = {0};     // config store backend ("nvs"/"memory")
};

// Boot-time init: provision device identity (NVS), load the persisted
// configuration, apply it to the shell, start the network task.
void begin();

// Once per main-loop iteration: applies pending remote configs, runs
// the startup-face timer. Cheap; never touches the radio.
void service(uint32_t now);

// User activity hint (touch / serial) — defers background syncs.
void noteUserActivity(uint32_t now);

// WebsiteApp / serial CLI actions.
bool portalStart();   // true when the portal actually opened
void portalStop();
void checkNow();

// Wi-Fi portal submit (called by the portal handler on the task).
void portalSubmitted(const char* ssid, const char* pass, const char* code);

// Status snapshot for UI / CLI (copy-out, loop-context safe).
void getStatus(Status* out);

// Serial CLI report printer (additive `wifi` command hook). The
// printer takes a caller context so captureless callbacks work.
void cliReport(void (*printLine)(const char* line, void* ctx), void* ctx);

}  // namespace web

// WebActions adapter for the WebsiteApp (ESP-side actions). The
// forward declaration lives at GLOBAL scope (inside `web` it would
// declare a phantom web::os::WebActions).
namespace os {
class WebActions;
}
namespace web {
os::WebActions* appActions();
}
