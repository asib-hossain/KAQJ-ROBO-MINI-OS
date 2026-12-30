// ============================================================
// era_sync.h — website sync state machine (pure, Arduino-free)
//
// Device-initiated synchronization with the OOFROBOT website:
//   - pairing: one POST /api/device/v1/pair with deviceId + secret +
//     a dashboard-issued pairing code; the response carries the device
//     token (NVS) and the current config.
//   - sync:    periodic POST /api/device/v1/sync carrying status; the
//     response carries either no change or a new validated config.
//
// Design rules (Owner requirements):
//   - the state machine itself never sleeps and never loops — each
//     tick() performs at most one HTTP request (the blocking part runs
//     on the network task; host tests inject a mock transport);
//   - invalid configs are REJECTED whole (last good config is kept)
//     and reported to the server on the next sync;
//   - failures back off exponentially up to a cap; 401 clears the
//     token (revoked) and requires a fresh pairing code;
//   - auto syncs defer while the user is interacting with the robot.
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "net/era_config.h"
#include "net/era_web_store.h"

namespace net {

// Poll cadence and backoff envelope (server can override the cadence
// with pollAfterSeconds, clamped here).
constexpr uint32_t SYNC_POLL_MS = 15u * 60u * 1000u;         // 15 min
constexpr uint32_t SYNC_POLL_MIN_MS = 60u * 1000u;           // 1 min floor
constexpr uint32_t SYNC_POLL_MAX_MS = 6u * 60u * 60u * 1000u;  // 6 h ceiling
constexpr uint32_t SYNC_BACKOFF_BASE_MS = 30u * 1000u;
constexpr uint32_t SYNC_BACKOFF_MAX_MS = 30u * 60u * 1000u;
constexpr uint8_t SYNC_BACKOFF_MAX_SHIFTS = 6;
// Auto syncs wait while the user touched/serial-ed the robot recently.
constexpr uint32_t SYNC_ACTIVE_DEFER_MS = 5u * 1000u;

// Endpoints (single source of truth for both request builders).
extern const char ERA_PATH_PAIR[];
extern const char ERA_PATH_SYNC[];
extern const char ERA_DEVICE_MODEL[];
constexpr size_t ERA_PAIRING_CODE_LEN = 7;  // 6 chars + NUL

struct HttpResponse {
  int status = 0;          // HTTP status or 0 on transport failure
  const char* body = nullptr;   // transport-owned, valid during the call
  size_t bodyLen = 0;
};

class WebTransport {
 public:
  virtual ~WebTransport() {}
  // Performs one blocking HTTPS round trip (network task context only).
  virtual HttpResponse postJson(const char* path, const char* body,
                                size_t bodyLen) = 0;
  virtual const char* lastError() const = 0;
};

// Receives validated configs in the caller's context (host tests: a
// recorder; ESP: a critical-section handoff to the OS loop).
class ConfigSink {
 public:
  virtual ~ConfigSink() {}
  virtual void onConfigAccepted(uint32_t version,
                                const EraRemoteConfig& cfg) = 0;
  virtual void onConfigRejected(const char* reason) = 0;
};

// Read-only device facts for the status payload.
class DeviceStats {
 public:
  virtual ~DeviceStats() {}
  virtual uint32_t uptimeSeconds() = 0;
  virtual int wifiRssi() = 0;  // dBm (approximate; 0 when unknown)
};

enum class SyncState : uint8_t {
  OFF = 0,         // layer not started / no identity
  NEEDS_WIFI,      // identity ok, no station link yet (wifi_link owns it)
  NEEDS_PAIRING,   // online-capable but no token (fresh or revoked)
  PAIRING,         // pair request in flight (transient within tick)
  ONLINE,          // paired; waiting for the next poll window
  SYNCING,         // sync request in flight (transient within tick)
  BACKOFF,         // retry scheduled after a failure
};

struct SyncStatus {
  SyncState state = SyncState::OFF;
  bool paired = false;
  uint32_t lastSyncAt = 0;          // tick of the last successful sync
  uint32_t nextAttemptAt = 0;       // earliest next automatic attempt
  uint8_t failures = 0;
  uint32_t appliedConfigVersion = 0;
  char lastError[48] = {0};
  char pollAfterNote[8] = {0};      // "server" when cadence came from server
};

class EraSync {
 public:
  // transport/store/sink/stats must outlive this object. `stats` may be
  // null (status payload then omits rssi).
  EraSync(WebTransport* transport, WebStore* store, ConfigSink* sink,
          DeviceStats* stats, const char* firmwareVersion);

  // Loads identity/token/config from the store. Never touches network.
  void begin(uint32_t now);

  // Steps the machine: at most one HTTP request per call. Safe to call
  // at any cadence; when nothing is due it returns immediately.
  void tick(uint32_t now);

  // Portal finished: submit the dashboard-issued pairing code.
  void startPairing(const char* pairingCode, uint32_t now);

  // Website app / CLI "check now": bypasses the defer + poll window.
  void requestCheckNow(uint32_t now);

  // Shell feeds user activity (touch/serial) so syncs defer while the
  // robot is being used. Each true call refreshes the activity window.
  void setUserActive(uint32_t now) { lastUserActivityAt_ = now; }

  // Called by the shell after it actually applied + persisted config.
  void notifyApplied(uint32_t version);

  // Called by the shell when apply failed device-side (rare; the
  // reason is reported to the server once, then cleared).
  void notifyApplyError(const char* reason);

  // Wi-Fi link status feeds the machine (station reachable?).
  void setLinkUp(bool up) { linkUp_ = up; }

  const SyncStatus& status() const { return status_; }

  // ---- request/response building (exposed for host tests) ----
  size_t buildPairRequest(const char* pairingCode, char* out,
                          size_t outLen) const;
  size_t buildSyncRequest(char* out, size_t outLen) const;
  // handle*Response: true = accepted (token/config stored, state set).
  bool handlePairResponse(const char* body, size_t len, uint32_t now);
  bool handleSyncResponse(const char* body, size_t len, uint32_t now);
  void noteTransportFailure(uint32_t now);
  void noteHttpFailure(int status, uint32_t now);

 private:
  void scheduleBackoff(uint32_t now, const char* reason);
  void scheduleNextPoll(uint32_t now, uint32_t overrideMs);
  void setError(const char* reason);
  bool userActiveNow(uint32_t now) const;
  bool attemptPair(uint32_t now);
  bool attemptSync(uint32_t now);
  void clearApplyError();

  WebTransport* transport_;
  WebStore* store_;
  ConfigSink* sink_;
  DeviceStats* stats_;
  char firmwareVersion_[16];

  SyncStatus status_;
  uint32_t pollAfterMs_ = SYNC_POLL_MS;
  uint32_t lastUserActivityAt_ = 0;
  bool linkUp_ = false;
  bool pendingCheckNow_ = false;
  char applyError_[64] = {0};
  char pairingCode_[ERA_PAIRING_CODE_LEN] = {0};
  bool pairRequested_ = false;
};

}  // namespace net
