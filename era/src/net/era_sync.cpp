// ============================================================
// era_sync.cpp — website sync state machine implementation
//
// Pure module (host-tested with a mock transport + fake clock). The
// ESP transport (era/src/net/era_https.cpp) provides the blocking HTTPS
// round trip; this file only decides WHEN to send and WHAT to accept.
// ============================================================
#include "net/era_sync.h"

#include <stdio.h>
#include <string.h>

namespace net {

const char ERA_PATH_PAIR[] = "/api/device/v1/pair";
const char ERA_PATH_SYNC[] = "/api/device/v1/sync";
const char ERA_DEVICE_MODEL[] = "era";

namespace {

uint32_t backoffDelay(uint8_t failures) {
  // first failure waits SYNC_BACKOFF_BASE_MS, then doubles
  uint8_t shifts = failures > 0 ? failures - 1 : 0;
  if (shifts > SYNC_BACKOFF_MAX_SHIFTS) shifts = SYNC_BACKOFF_MAX_SHIFTS;
  uint64_t delay = (uint64_t)SYNC_BACKOFF_BASE_MS << shifts;
  if (delay > SYNC_BACKOFF_MAX_MS) delay = SYNC_BACKOFF_MAX_MS;
  return (uint32_t)delay;
}

void clampPoll(uint32_t* ms) {
  if (*ms < SYNC_POLL_MIN_MS) *ms = SYNC_POLL_MIN_MS;
  if (*ms > SYNC_POLL_MAX_MS) *ms = SYNC_POLL_MAX_MS;
}

}  // namespace

EraSync::EraSync(WebTransport* transport, WebStore* store, ConfigSink* sink,
                 DeviceStats* stats, const char* firmwareVersion)
    : transport_(transport),
      store_(store),
      sink_(sink),
      stats_(stats),
      pollAfterMs_(SYNC_POLL_MS) {
  snprintf(firmwareVersion_, sizeof(firmwareVersion_), "%s",
           firmwareVersion != nullptr ? firmwareVersion : "0.0.0");
  status_ = SyncStatus{};
  status_.state = SyncState::OFF;
}

void EraSync::setError(const char* reason) {
  if (reason == nullptr) reason = "unknown";
  if (reason == status_.lastError) return;  // same buffer: keep as-is
  snprintf(status_.lastError, sizeof(status_.lastError), "%s", reason);
}

void EraSync::scheduleNextPoll(uint32_t now, uint32_t overrideMs) {
  uint32_t ms = overrideMs;
  clampPoll(&ms);
  if (ms != SYNC_POLL_MS) {
    snprintf(status_.pollAfterNote, sizeof(status_.pollAfterNote), "server");
  } else {
    status_.pollAfterNote[0] = '\0';
  }
  pollAfterMs_ = ms;
  status_.nextAttemptAt = now + ms;
}

void EraSync::scheduleBackoff(uint32_t now, const char* reason) {
  status_.failures++;
  status_.state = SyncState::BACKOFF;
  uint32_t delay = backoffDelay(status_.failures);
  status_.nextAttemptAt = now + delay;
  setError(reason);
}

void EraSync::begin(uint32_t now) {
  status_.state = SyncState::OFF;
  status_.paired = false;
  status_.failures = 0;
  status_.lastSyncAt = 0;
  status_.nextAttemptAt = now;
  status_.appliedConfigVersion = 0;
  status_.lastError[0] = '\0';
  status_.pollAfterNote[0] = '\0';

  if (!store_->hasIdentity()) {
    status_.state = SyncState::OFF;  // ESP layer provisions identity first
    return;
  }
  char token[WEB_TOKEN_HEX_LEN];
  uint32_t storedVersion = 0;
  EraRemoteConfig stored{};
  if (store_->loadConfig(&storedVersion, &stored)) {
    status_.appliedConfigVersion = storedVersion;
  }
  if (store_->loadToken(token)) {
    status_.paired = true;
    status_.state = SyncState::ONLINE;
    scheduleNextPoll(now, SYNC_POLL_MS);
  } else {
    status_.state = SyncState::NEEDS_PAIRING;
    scheduleNextPoll(now, SYNC_POLL_MS);  // nextAttemptAt unused here
  }
}

bool EraSync::userActiveNow(uint32_t now) const {
  return lastUserActivityAt_ != 0 &&
         now - lastUserActivityAt_ < SYNC_ACTIVE_DEFER_MS;
}

void EraSync::requestCheckNow(uint32_t now) {
  if (status_.state == SyncState::OFF) return;
  pendingCheckNow_ = true;
  status_.nextAttemptAt = now;  // due immediately
  // a manual check cancels a pending backoff window
  if (status_.state == SyncState::BACKOFF) {
    status_.failures = 0;
    status_.state = status_.paired ? SyncState::ONLINE : SyncState::NEEDS_PAIRING;
  }
}

void EraSync::startPairing(const char* pairingCode, uint32_t now) {
  if (pairingCode == nullptr || strlen(pairingCode) == 0 ||
      strlen(pairingCode) >= ERA_PAIRING_CODE_LEN) {
    setError("bad_pairing_code");
    return;
  }
  snprintf(pairingCode_, sizeof(pairingCode_), "%s", pairingCode);
  pairRequested_ = true;
  status_.nextAttemptAt = now;  // attempt on the next tick
  if (status_.state == SyncState::BACKOFF || status_.state == SyncState::ONLINE) {
    status_.state = SyncState::NEEDS_PAIRING;
    status_.paired = false;
  }
}

void EraSync::notifyApplied(uint32_t version) {
  status_.appliedConfigVersion = version;
}

void EraSync::notifyApplyError(const char* reason) {
  if (reason == nullptr) reason = "apply_failed";
  snprintf(applyError_, sizeof(applyError_), "%s", reason);
}

void EraSync::clearApplyError() { applyError_[0] = '\0'; }

void EraSync::tick(uint32_t now) {
  if (status_.state == SyncState::OFF) return;

  if (!linkUp_) {
    if (status_.state != SyncState::NEEDS_WIFI &&
        status_.state != SyncState::NEEDS_PAIRING) {
      status_.state = SyncState::NEEDS_WIFI;
    }
    return;  // wifi_link reports progress separately; nothing to do
  }

  if (status_.state == SyncState::NEEDS_WIFI) {
    status_.state = status_.paired ? SyncState::ONLINE : SyncState::NEEDS_PAIRING;
  }

  if (now < status_.nextAttemptAt) return;  // not due yet
  if (!pendingCheckNow_ && userActiveNow(now)) return;  // defer auto sync

  if (!status_.paired) {
    // Pair only when the portal actually submitted a code — never spam
    // the pair endpoint while the robot merely lacks a token.
    if (!pairRequested_) return;
    attemptPair(now);
    return;
  }
  attemptSync(now);
}

size_t EraSync::buildPairRequest(const char* pairingCode, char* out,
                                 size_t outLen) const {
  WebIdentity id{};
  if (!store_->loadIdentity(&id)) return 0;
  snprintf(out, outLen,
           "{\"deviceId\":\"%s\",\"secret\":\"%s\",\"model\":\"%s\","
           "\"firmwareVersion\":\"%s\",\"pairingCode\":\"%s\"}",
           id.deviceId, id.secret, ERA_DEVICE_MODEL, firmwareVersion_,
           pairingCode);
  return strlen(out);
}

size_t EraSync::buildSyncRequest(char* out, size_t outLen) const {
  const uint32_t up = stats_ != nullptr ? stats_->uptimeSeconds() : 0;
  const int rssi = stats_ != nullptr ? stats_->wifiRssi() : 0;
  if (applyError_[0] != '\0') {
    snprintf(out, outLen,
             "{\"firmwareVersion\":\"%s\",\"uptimeSeconds\":%lu,"
             "\"rssi\":%d,\"appliedConfigVersion\":%lu,\"error\":\"%s\"}",
             firmwareVersion_, (unsigned long)up, rssi,
             (unsigned long)status_.appliedConfigVersion, applyError_);
  } else {
    snprintf(out, outLen,
             "{\"firmwareVersion\":\"%s\",\"uptimeSeconds\":%lu,"
             "\"rssi\":%d,\"appliedConfigVersion\":%lu,\"error\":null}",
             firmwareVersion_, (unsigned long)up, rssi,
             (unsigned long)status_.appliedConfigVersion);
  }
  return strlen(out);
}

bool EraSync::attemptPair(uint32_t now) {
  if (!pairRequested_) {
    status_.state = SyncState::NEEDS_PAIRING;
    return false;
  }
  char body[512];
  size_t len = buildPairRequest(pairingCode_, body, sizeof(body));
  if (len == 0) {
    status_.state = SyncState::OFF;
    setError("no_identity");
    return false;
  }
  status_.state = SyncState::PAIRING;
  HttpResponse resp = transport_->postJson(ERA_PATH_PAIR, body, len);
  if (resp.status == 0) {
    noteTransportFailure(now);
    return false;
  }
  if (resp.status == 200 && handlePairResponse(resp.body, resp.bodyLen, now)) {
    pairRequested_ = false;
    pairingCode_[0] = '\0';
    status_.paired = true;
    status_.failures = 0;
    status_.state = SyncState::ONLINE;
    scheduleNextPoll(now, pollAfterMs_);
    return true;
  }
  if (resp.status == 200) {
    // handler kept its specific error (bad_pair_response / config_* /
    // missing_token): show it in the portal, back off quietly
    scheduleBackoff(now, status_.lastError);
    return false;
  }
  noteHttpFailure(resp.status, now);
  return false;
}

bool EraSync::attemptSync(uint32_t now) {
  char body[320];
  size_t len = buildSyncRequest(body, sizeof(body));
  status_.state = SyncState::SYNCING;
  HttpResponse resp = transport_->postJson(ERA_PATH_SYNC, body, len);
  pendingCheckNow_ = false;
  if (resp.status == 0) {
    noteTransportFailure(now);
    return false;
  }
  if (resp.status == 200 && handleSyncResponse(resp.body, resp.bodyLen, now)) {
    status_.failures = 0;
    status_.state = SyncState::ONLINE;
    status_.lastSyncAt = now;
    scheduleNextPoll(now, pollAfterMs_);
    clearApplyError();
    return true;
  }
  if (resp.status == 200) {
    // handler kept its specific error (bad_sync_response / config_*):
    // back off without overwriting it with a generic http_200 tag
    scheduleBackoff(now, status_.lastError);
    return false;
  }
  noteHttpFailure(resp.status, now);
  return false;
}

bool EraSync::handlePairResponse(const char* body, size_t len, uint32_t now) {
  (void)now;
  json::LiteJson doc;
  if (!doc.parse(body, len)) {
    setError("bad_pair_response");
    return false;
  }
  char token[WEB_TOKEN_HEX_LEN];
  if (!doc.getString("token", token, sizeof(token)) ||
      strlen(token) != WEB_TOKEN_HEX_LEN - 1) {
    setError("missing_token");
    return false;
  }
  EraRemoteConfig cfg{};
  uint32_t version = 0;
  bool hasCfg = doc.typeOf("config") == json::Type::OBJ;
  if (hasCfg) {
    ConfigStatus s = eraConfigFromJson(doc, "config.", &cfg);
    if (s != ConfigStatus::OK) {
      setError(configStatusName(s));
      return false;  // a bad config in a pair response fails the pair
    }
    version = cfg.configVersion;
  }
  store_->saveToken(token);
  if (hasCfg) {
    store_->saveConfig(version, cfg);
    status_.appliedConfigVersion = version;
    sink_->onConfigAccepted(version, cfg);
  }
  return true;
}

bool EraSync::handleSyncResponse(const char* body, size_t len, uint32_t now) {
  (void)now;
  json::LiteJson doc;
  if (!doc.parse(body, len)) {
    setError("bad_sync_response");
    return false;
  }
  long pollAfter = 0;
  if (doc.getInt("pollAfterSeconds", &pollAfter) && pollAfter > 0) {
    scheduleNextPoll(now, (uint32_t)pollAfter * 1000u);
  }
  if (doc.typeOf("config") != json::Type::OBJ) {
    return true;  // no change
  }
  // Validate against the CURRENT stored config as the base: a partial
  // update keeps previous values; an invalid field rejects the whole
  // object and the robot keeps the last good configuration.
  uint32_t prevVersion = 0;
  EraRemoteConfig base{};
  store_->loadConfig(&prevVersion, &base);
  ConfigStatus s = eraConfigFromJson(doc, "config.", &base);
  if (s != ConfigStatus::OK) {
    setError(configStatusName(s));
    sink_->onConfigRejected(configStatusName(s));
    return false;
  }
  if (base.configVersion <= prevVersion) {
    return true;  // stale/duplicate — nothing to apply
  }
  store_->saveConfig(base.configVersion, base);
  status_.appliedConfigVersion = base.configVersion;
  sink_->onConfigAccepted(base.configVersion, base);
  return true;
}

void EraSync::noteTransportFailure(uint32_t now) {
  const char* err = transport_->lastError();
  scheduleBackoff(now, err != nullptr ? err : "network_error");
}

void EraSync::noteHttpFailure(int status, uint32_t now) {
  char buf[24];
  snprintf(buf, sizeof(buf), "http_%d", status);
  if (status == 401) {
    // token revoked/invalid: require a fresh pairing code
    store_->clearToken();
    status_.paired = false;
    pairRequested_ = false;
    status_.state = SyncState::NEEDS_PAIRING;
    status_.failures = 0;
    setError("token_revoked");
    return;
  }
  scheduleBackoff(now, buf);
}

}  // namespace net
