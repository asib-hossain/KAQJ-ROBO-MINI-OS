// ============================================================
// test_era_web.cpp — website connection layer (pure modules)
//
// Covers: json_lite bounded scanner, era_config parse/validate/clamp
// (the firmware-side mirror of the website's era-config.ts), the
// memory web store, and the era_sync state machine: pairing, polling,
// backoff, token revocation, invalid-config rejection, server cadence
// override, user-activity deferral, manual check-now, and non-blocking
// behavior (at most one request per tick, no work when not due).
// ============================================================
#include <stdio.h>
#include <string.h>

#include "net/era_config.h"
#include "net/era_sync.h"
#include "net/era_web_store.h"
#include "net/json_lite.h"
#include "ui/theme.h"

#include "test_main.h"

using namespace net;

namespace {

const char* const VALID_CFG =
    // 0.6.3 backward compatibility: configs saved by pre-0.6.3
    // dashboards still carry the legacy face.* emotion fields. They
    // are IGNORED now (the original Era face engine was removed) and
    // must NOT abort the parse.
    "{\"schemaVersion\":1,\"configVersion\":7,\"face\":{\"startupEmotion\":"
    "\"happy\",\"idleEmotion\":\"curious\",\"autoEmotions\":false},\"theme\":"
    "\"classic-light\",\"contrast\":180}";

// 64 hex chars — exactly WEB_TOKEN_HEX_LEN - 1
const char* const VALID_TOKEN =
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

void pairResponse(char* out, size_t outLen, const char* cfgJson) {
  snprintf(out, outLen,
           "{\"token\":\"%s\",\"config\":%s,\"serverTime\":1766}",
           VALID_TOKEN, cfgJson);
}

struct MockTransport : public WebTransport {
  int nextStatus = 0;  // 0 => transport-level failure
  const char* nextBody = "";
  const char* nextErr = nullptr;
  int calls = 0;
  char lastPath[64] = {0};
  char lastBody[512] = {0};

  HttpResponse postJson(const char* path, const char* body,
                        size_t bodyLen) override {
    (void)bodyLen;
    calls++;
    snprintf(lastPath, sizeof(lastPath), "%s", path);
    snprintf(lastBody, sizeof(lastBody), "%s", body);
    HttpResponse r;
    r.status = nextStatus;
    r.body = nextBody;
    r.bodyLen = strlen(nextBody);
    return r;
  }
  const char* lastError() const override {
    return nextErr != nullptr ? nextErr : "none";
  }
};

struct SinkRecorder : public ConfigSink {
  int accepted = 0;
  int rejected = 0;
  uint32_t lastVersion = 0;
  EraRemoteConfig lastCfg{};
  char lastReason[32] = {0};
  void onConfigAccepted(uint32_t v, const EraRemoteConfig& cfg) override {
    accepted++;
    lastVersion = v;
    lastCfg = cfg;
  }
  void onConfigRejected(const char* reason) override {
    rejected++;
    snprintf(lastReason, sizeof(lastReason), "%s", reason);
  }
};

struct FakeStats : public DeviceStats {
  uint32_t up = 120;
  int rssi = -58;
  uint32_t uptimeSeconds() override { return up; }
  int wifiRssi() override { return rssi; }
};

// Consistent time base: the fixture begins at T0 and pairOk() pairs at T0.
constexpr uint32_t T0 = 1000;

struct Fixture {
  MockTransport transport;
  SinkRecorder sink;
  FakeStats stats;
  MemoryWebStore store;
  EraSync* sync = nullptr;

  Fixture() {
    WebIdentity id{};
    snprintf(id.deviceId, sizeof(id.deviceId), "AA:BB:CC:DD:EE:FF");
    snprintf(id.secret, sizeof(id.secret), "%s", VALID_TOKEN);
    store.saveIdentity(id);
    sync = new EraSync(&transport, &store, &sink, &stats, "0.4.0");
    sync->begin(T0);
    sync->setLinkUp(true);
  }
  ~Fixture() { delete sync; }

  void pairOk(uint32_t now) {
    char body[512];
    pairResponse(body, sizeof(body), VALID_CFG);
    transport.nextStatus = 200;
    transport.nextBody = body;
    sync->startPairing("ABC234", now);
    sync->tick(now);
  }
};

}  // namespace

void run_era_web_tests() {
  // ================= json_lite =================
  {
    json::LiteJson j;
    const char* flat = "{\"a\":1,\"b\":\"two\",\"c\":true,\"d\":null}";
    CHECK(j.parse(flat, strlen(flat)));
    long n = 0;
    CHECK(j.getInt("a", &n) && n == 1);
    char s[32];
    CHECK(j.getString("b", s, sizeof(s)) && strcmp(s, "two") == 0);
    bool b = false;
    CHECK(j.getBool("c", &b) && b);
    CHECK(j.typeOf("d") == json::Type::NIL);
    CHECK(!j.getInt("b", &n));  // type-checked accessors
    CHECK(!j.getBool("a", &b));
    CHECK(!j.has("missing"));

    // nesting flattens to dotted paths
    const char* doc =
        "{\"config\":{\"schemaVersion\":1,\"face\":{\"startupEmotion\":"
        "\"happy\"}},\"serverTime\":99}";
    CHECK(j.parse(doc, strlen(doc)));
    CHECK(j.typeOf("config") == json::Type::OBJ);
    CHECK(j.getInt("config.schemaVersion", &n) && n == 1);
    CHECK(j.getString("config.face.startupEmotion", s, sizeof(s)) &&
          strcmp(s, "happy") == 0);
    CHECK(j.getInt("serverTime", &n) && n == 99);

    // escapes
    const char* esc = "{\"p\":\"a\\\"b\\\\c\"}";
    CHECK(j.parse(esc, strlen(esc)));
    CHECK(j.getString("p", s, sizeof(s)) && strcmp(s, "a\"b\\c") == 0);

    // empty object + empty nested object (the nested container itself
    // is recorded so typeOf() can see it)
    CHECK(j.parse("{}", 2));
    CHECK(j.entryCount() == 0);
    const char* emptyNested = "{\"e\":{}}";
    CHECK(j.parse(emptyNested, strlen(emptyNested)));
    CHECK(j.entryCount() == 1);
    CHECK(j.typeOf("e") == json::Type::OBJ);

    // malformed inputs fail closed
    const char* bad[] = {
        "{",                                 // truncated
        "{}x",                               // trailing garbage
        "{\"a\":}",                          // missing value
        "{\"a\" 1}",                         // missing colon
        "{\"a\":\"unterminated}",            // unterminated string
        "{\"a\":tru}",                       // bad literal
        "{\"a\":1.5}",                       // fraction rejected
        "{\"a\":\"\\u0041\"}",               // \u unsupported
        "[1,2]",                             // not an object
        "",                                  // empty
        "{\"a\":1}{",                        // garbage after
        "{\"a\":1,}",                        // trailing comma
        "null",                              // scalar root
    };
    for (const char* t : bad) {
      CHECK(!j.parse(t, strlen(t)));
    }

    // depth cap: 7 nested objects > MAX_DEPTH (6)
    const char* deep = "{\"a\":{\"b\":{\"c\":{\"d\":{\"e\":{\"f\":{\"g\":1}}}}}}}";
    CHECK(!j.parse(deep, strlen(deep)));
    // 6 nested objects parse fine
    const char* ok6 = "{\"a\":{\"b\":{\"c\":{\"d\":{\"e\":{\"f\":1}}}}}}";
    CHECK(j.parse(ok6, strlen(ok6)));

    // oversize document
    char big[json::MAX_DOC + 8];
    memset(big, ' ', sizeof(big));
    big[0] = '{';
    big[sizeof(big) - 2] = '}';
    big[sizeof(big) - 1] = '\0';
    CHECK(!j.parse(big, sizeof(big) - 1));

    // entry cap: 41 scalars exceeds MAX_ENTRIES (40)
    char many[1024];
    size_t o = 0;
    o += (size_t)snprintf(many + o, sizeof(many) - o, "{");
    for (int i = 0; i < 41; i++) {
      o += (size_t)snprintf(many + o, sizeof(many) - o, "%s\"k%d\":%d",
                            i == 0 ? "" : ",", i, i);
    }
    snprintf(many + o, sizeof(many) - o, "}");
    CHECK(j.parse(many, strlen(many)) == false);
  }

  // ====== era_config: face vocabulary (0.6.3 single engine) ======
  // The legacy 14-emotion original-Era table (ERA_EMOTION_*,
  // eraEmotionIndex) was REMOVED together with the original Era face
  // engine. The only face vocabulary is the 25-expression pack table
  // (mirrored exhaustively in test_facepack.cpp / test_single_engine).
  CHECK(net::ERA_FACE_PACK_COUNT == 25);
  CHECK(eraFacePackIndex("rainbow") == 20);
  CHECK(eraFacePackIndex(nullptr) >= net::ERA_FACE_PACK_COUNT);
  CHECK(eraFacePackIndex("") >= net::ERA_FACE_PACK_COUNT);
  CHECK(eraFacePackIndex("POLICE") >= net::ERA_FACE_PACK_COUNT);  // exact-match only

  // themes: exactly the firmware registry
  CHECK(isSupportedTheme("classic-dark"));
  CHECK(isSupportedTheme("classic-light"));
  CHECK(isSupportedTheme("clean"));
  CHECK(!isSupportedTheme("rgb-rainbow"));
  CHECK(!isSupportedTheme(""));
  CHECK(!isSupportedTheme(nullptr));
  CHECK(strcmp(ui::resolveTheme("classic-light")->id, "classic-light") == 0);
  CHECK(ui::resolveTheme("classic-light")->invert == true);
  CHECK(ui::resolveTheme("classic-dark")->invert == false);
  CHECK(ui::resolveTheme("clean")->invert == false);

  // contrast default matches the panel default (settings 0xCF)
  CHECK(ERA_CONTRAST_DEFAULT == 0xCF);
  CHECK(ERA_CONTRAST_MIN <= ERA_CONTRAST_MAX);

  // ================= era_config: parsing =================
  {
    EraRemoteConfig cfg;  // defaults
    CHECK(parseEraConfig(VALID_CFG, strlen(VALID_CFG), &cfg) ==
          ConfigStatus::OK);
    CHECK(cfg.schemaVersion == 1);
    CHECK(cfg.configVersion == 7);
    // 0.6.3: the legacy face.* fields are ignored (single face engine);
    // the parse above succeeding with them present IS the compat proof.
    CHECK(strcmp(cfg.theme, "classic-light") == 0);
    CHECK(cfg.invert == true);
    CHECK(cfg.contrast == 180);
    CHECK(cfg.facePackSet == false);
    CHECK(cfg.facePack.index == 0);

    // absent fields keep defaults
    const char* minimal = "{\"schemaVersion\":1,\"configVersion\":1,"
                          "\"theme\":\"classic-dark\"}";
    EraRemoteConfig m;
    CHECK(parseEraConfig(minimal, strlen(minimal), &m) == ConfigStatus::OK);
    CHECK(m.facePackSet == false);
    CHECK(m.facePack.index == 0);
    CHECK(m.facePack.enabled == false);  // legacy selector default
    CHECK(m.contrast == ERA_CONTRAST_DEFAULT);
    CHECK(m.invert == false);

    // 0.6.3: legacy face.* fields are accepted and ignored — old saved
    // configs (even nonsense emotions) keep syncing without aborting.
    const char* legacyFace =
        "{\"schemaVersion\":1,\"configVersion\":3,\"theme\":\"classic-dark\","
        "\"face\":{\"startupEmotion\":\"winking\",\"idleEmotion\":5,"
        "\"autoEmotions\":\"yes\"}}";
    CHECK(parseEraConfig(legacyFace, strlen(legacyFace), &m) ==
          ConfigStatus::OK);

    // unknown extra fields are ignored (forward compatible)
    const char* extra = "{\"schemaVersion\":1,\"configVersion\":2,"
                        "\"theme\":\"clean\",\"contrast\":128,"
                        "\"rgbColor\":\"red\",\"pins\":{\"sda\":9}}";
    CHECK(parseEraConfig(extra, strlen(extra), &m) == ConfigStatus::OK);
    CHECK(strcmp(m.theme, "clean") == 0);
    CHECK(m.contrast == 128);

    // ---- rejections (fail-closed: previous config untouched) ----
    struct BadCase {
      const char* json;
      ConfigStatus expect;
    } badCases[] = {
        {"{\"configVersion\":1,\"theme\":\"classic-dark\"}",
         ConfigStatus::BAD_SCHEMA},
        {"{\"schemaVersion\":2,\"configVersion\":1,\"theme\":\"classic-dark\"}",
         ConfigStatus::BAD_SCHEMA},
        {"{\"schemaVersion\":1,\"theme\":\"classic-dark\"}",
         ConfigStatus::BAD_FIELD},
        {"{\"schemaVersion\":1,\"configVersion\":0,\"theme\":\"classic-dark\"}",
         ConfigStatus::BAD_FIELD},
        {"{\"schemaVersion\":1,\"configVersion\":3,\"theme\":\"neon\"}",
         ConfigStatus::BAD_FIELD},
        {"{\"schemaVersion\":1,\"configVersion\":3,\"theme\":\"classic-dark\","
         "\"contrast\":\"bright\"}",
         ConfigStatus::BAD_FIELD},
        {"{\"schemaVersion\":1,\"configVersion\":3,\"contrast\":100}",
         ConfigStatus::BAD_FIELD},
        {"{\"schemaVersion\":1,\"configVersion\":3,\"theme\":\"classic-dark\"",
         ConfigStatus::MALFORMED},
        {"not json at all", ConfigStatus::MALFORMED},
    };
    for (const BadCase& t : badCases) {
      EraRemoteConfig keep;
      (void)parseEraConfig(VALID_CFG, strlen(VALID_CFG), &keep);
      ConfigStatus st = parseEraConfig(t.json, strlen(t.json), &keep);
      CHECK(st == t.expect);
      CHECK(keep.configVersion == 7);  // fail-closed
      CHECK(strcmp(keep.theme, "classic-light") == 0);
    }

    // contrast clamping into the safe range
    EraRemoteConfig c;
    const char* lo = "{\"schemaVersion\":1,\"configVersion\":4,"
                     "\"theme\":\"clean\",\"contrast\":0}";
    CHECK(parseEraConfig(lo, strlen(lo), &c) == ConfigStatus::OK);
    CHECK(c.contrast == ERA_CONTRAST_MIN);
    const char* hi = "{\"schemaVersion\":1,\"configVersion\":4,"
                     "\"theme\":\"clean\",\"contrast\":1000}";
    CHECK(parseEraConfig(hi, strlen(hi), &c) == ConfigStatus::OK);
    CHECK(c.contrast == ERA_CONTRAST_MAX);

    // oversize payload
    char big[json::MAX_DOC + 8];
    memset(big, ' ', sizeof(big));
    big[0] = '{';
    big[sizeof(big) - 2] = '}';
    big[sizeof(big) - 1] = '\0';
    CHECK(parseEraConfig(big, sizeof(big) - 1, &c) == ConfigStatus::TOO_LARGE);

    // envelope form ("config." prefix) used by pair/sync responses
    json::LiteJson doc;
    const char* envelope =
        "{\"config\":{\"schemaVersion\":1,\"configVersion\":9,\"theme\":"
        "\"clean\",\"contrast\":90},\"pollAfterSeconds\":600}";
    CHECK(doc.parse(envelope, strlen(envelope)));
    EraRemoteConfig env;
    CHECK(eraConfigFromJson(doc, "config.", &env) == ConfigStatus::OK);
    CHECK(env.configVersion == 9);
    CHECK(env.contrast == 90);
    CHECK(strcmp(env.theme, "clean") == 0);
  }

  // ================= MemoryWebStore round-trips =================
  {
    MemoryWebStore s;
    WebIdentity id{};
    CHECK(!s.hasIdentity());
    CHECK(!s.loadIdentity(&id));
    snprintf(id.deviceId, sizeof(id.deviceId), "11:22:33:44:55:66");
    snprintf(id.secret, sizeof(id.secret), "%s", VALID_TOKEN);
    CHECK(s.saveIdentity(id));
    WebIdentity back{};
    CHECK(s.loadIdentity(&back));
    CHECK(strcmp(back.deviceId, "11:22:33:44:55:66") == 0);
    CHECK(strcmp(back.secret, VALID_TOKEN) == 0);
    CHECK(s.hasIdentity());

    char tok[WEB_TOKEN_HEX_LEN];
    CHECK(!s.loadToken(tok));
    CHECK(s.saveToken(VALID_TOKEN));
    CHECK(s.loadToken(tok) && strcmp(tok, VALID_TOKEN) == 0);
    s.clearToken();
    CHECK(!s.loadToken(tok));

    char ssid[WEB_SSID_MAX];
    char pass[WEB_PASS_MAX];
    CHECK(!s.hasWifi());
    CHECK(!s.saveWifi("", "pw"));  // empty ssid rejected
    CHECK(!s.saveWifi("home-wifi", nullptr));
    CHECK(s.saveWifi("home-wifi", "pw-123"));
    CHECK(s.hasWifi());
    CHECK(s.loadWifi(ssid, sizeof(ssid), pass, sizeof(pass)));
    CHECK(strcmp(ssid, "home-wifi") == 0);
    CHECK(strcmp(pass, "pw-123") == 0);
    CHECK(!s.saveWifi("an-ssid-that-is-way-way-way-too-long-for-this", "x"));
    s.clearWifi();
    CHECK(!s.hasWifi());

    uint32_t v = 0;
    EraRemoteConfig cfg;
    CHECK(!s.loadConfig(&v, &cfg));
    CHECK(s.saveConfig(42, cfg));
    v = 0;
    CHECK(s.loadConfig(&v, &cfg) && v == 42);
    CHECK(strcmp(s.backend(), "memory") == 0);
  }

  // ================= EraSync state machine =================
  {
    // ---- no identity => OFF, nothing ever runs ----
    MemoryWebStore empty;
    MockTransport t1;
    SinkRecorder s1;
    EraSync off(&t1, &empty, &s1, nullptr, "0.4.0");
    off.begin(0);
    CHECK(off.status().state == SyncState::OFF);
    off.setLinkUp(true);
    off.tick(1000000);
    CHECK(t1.calls == 0);

    Fixture f;
    // fresh device: identity but no token
    CHECK(f.sync->status().state == SyncState::NEEDS_PAIRING);
    CHECK(!f.sync->status().paired);

    // no code submitted: ticks never spam the pair endpoint
    f.sync->tick(T0 + 1);
    f.sync->tick(T0 + 60000);
    CHECK(f.transport.calls == 0);

    // ---- pairing success ----
    char pairBody[512];
    pairResponse(pairBody, sizeof(pairBody), VALID_CFG);
    f.transport.nextStatus = 200;
    f.transport.nextBody = pairBody;
    f.sync->startPairing("ABC234", T0);
    f.sync->tick(T0);
    CHECK(f.transport.calls == 1);
    CHECK(strcmp(f.transport.lastPath, "/api/device/v1/pair") == 0);
    CHECK(strstr(f.transport.lastBody, "\"deviceId\":\"AA:BB:CC:DD:EE:FF\"") !=
          nullptr);
    CHECK(strstr(f.transport.lastBody, "\"secret\":\"") != nullptr);
    CHECK(strstr(f.transport.lastBody, "\"model\":\"era\"") != nullptr);
    CHECK(strstr(f.transport.lastBody, "\"firmwareVersion\":\"0.4.0\"") !=
          nullptr);
    CHECK(strstr(f.transport.lastBody, "\"pairingCode\":\"ABC234\"") != nullptr);
    CHECK(f.sync->status().state == SyncState::ONLINE);
    CHECK(f.sync->status().paired);
    CHECK(f.sink.accepted == 1);
    CHECK(f.sink.lastVersion == 7);
    // 0.6.3: the config carries theme/contrast/pack only — the legacy
    // face emotion fields arrive but are not representable anymore.
    CHECK(f.sink.lastCfg.invert == true);
    CHECK(strcmp(f.sink.lastCfg.theme, "classic-light") == 0);
    char tok[WEB_TOKEN_HEX_LEN];
    CHECK(f.store.loadToken(tok) && strcmp(tok, VALID_TOKEN) == 0);
    uint32_t v = 0;
    EraRemoteConfig cfg;
    CHECK(f.store.loadConfig(&v, &cfg) && v == 7);

    // ---- poll window: no request before due (non-blocking) ----
    int before = f.transport.calls;
    f.sync->tick(T0 + SYNC_POLL_MS - 1);
    CHECK(f.transport.calls == before);
    CHECK(f.sync->status().state == SyncState::ONLINE);

    // ---- sync request shape + server cadence honored ----
    f.transport.nextStatus = 200;
    f.transport.nextBody = "{\"config\":null,\"pollAfterSeconds\":900}";
    f.sync->tick(T0 + SYNC_POLL_MS);
    CHECK(f.transport.calls == before + 1);
    CHECK(strcmp(f.transport.lastPath, "/api/device/v1/sync") == 0);
    CHECK(strstr(f.transport.lastBody, "\"firmwareVersion\":\"0.4.0\"") !=
          nullptr);
    CHECK(strstr(f.transport.lastBody, "\"uptimeSeconds\":120") != nullptr);
    CHECK(strstr(f.transport.lastBody, "\"rssi\":-58") != nullptr);
    CHECK(strstr(f.transport.lastBody, "\"appliedConfigVersion\":7") != nullptr);
    CHECK(strstr(f.transport.lastBody, "\"error\":null") != nullptr);
    CHECK(f.sync->status().lastSyncAt == T0 + SYNC_POLL_MS);
    CHECK(f.sync->status().failures == 0);
    CHECK(f.sync->status().nextAttemptAt == T0 + SYNC_POLL_MS + 900u * 1000u);

    // ---- at most ONE request per tick ----
    before = f.transport.calls;
    f.transport.nextBody = "{\"config\":null}";
    f.sync->tick(T0 + SYNC_POLL_MS + 900u * 1000u);
    CHECK(f.transport.calls == before + 1);

    // ---- new config applies; stale/duplicate versions are skipped ----
    const char* CFG_V8 =
        "{\"config\":{\"schemaVersion\":1,\"configVersion\":8,\"theme\":"
        "\"clean\",\"contrast\":128},\"pollAfterSeconds\":900}";
    f.transport.nextBody = CFG_V8;
    before = f.transport.calls;
    f.sync->tick(T0 + SYNC_POLL_MS + 1800u * 1000u);
    CHECK(f.transport.calls == before + 1);
    CHECK(f.sink.accepted == 2);
    CHECK(f.sink.lastVersion == 8);
    CHECK(strcmp(f.sink.lastCfg.theme, "clean") == 0);
    CHECK(f.sink.lastCfg.invert == false);
    CHECK(f.sync->status().appliedConfigVersion == 8);

    f.transport.nextBody = CFG_V8;  // same version again
    before = f.transport.calls;
    f.sync->tick(T0 + SYNC_POLL_MS + 2700u * 1000u);
    CHECK(f.transport.calls == before + 1);
    CHECK(f.sink.accepted == 2);  // skipped, no re-apply

    // ---- invalid config rejected whole; last good config kept ----
    const char* CFG_BAD =
        "{\"config\":{\"schemaVersion\":1,\"configVersion\":9,\"theme\":"
        "\"rgb-rainbow\"}}";
    f.transport.nextBody = CFG_BAD;
    before = f.transport.calls;
    f.sync->tick(T0 + SYNC_POLL_MS + 3600u * 1000u);
    CHECK(f.transport.calls == before + 1);
    CHECK(f.sink.rejected == 1);
    CHECK(strcmp(f.sink.lastReason, "bad_field") == 0);
    CHECK(f.sync->status().appliedConfigVersion == 8);  // unchanged
    f.store.loadConfig(&v, &cfg);
    CHECK(v == 8 && strcmp(cfg.theme, "clean") == 0);
    CHECK(f.sync->status().state == SyncState::BACKOFF);

    // backoff: failure #1 => 30 s
    before = f.transport.calls;
    f.transport.nextBody = "{\"config\":null}";
    f.sync->tick(T0 + SYNC_POLL_MS + 3600u * 1000u + SYNC_BACKOFF_BASE_MS - 1);
    CHECK(f.transport.calls == before);
    f.sync->tick(T0 + SYNC_POLL_MS + 3600u * 1000u + SYNC_BACKOFF_BASE_MS);
    CHECK(f.transport.calls == before + 1);
    CHECK(f.sync->status().failures == 0);  // success resets

    // ---- transport failure -> exponential backoff with cap ----
    // (the previous success armed a 900 s server window; start past it
    // and step well beyond every backoff delay so each tick is due)
    f.transport.nextStatus = 0;
    f.transport.nextErr = "tls_timeout";
    const uint32_t baseT =
        T0 + SYNC_POLL_MS + 3600u * 1000u + SYNC_BACKOFF_BASE_MS + 900u * 1000u;
    uint32_t t = baseT;
    const uint32_t expectedDelays[4] = {
        SYNC_BACKOFF_BASE_MS, SYNC_BACKOFF_BASE_MS * 2,
        SYNC_BACKOFF_BASE_MS * 4, SYNC_BACKOFF_BASE_MS * 8};
    for (int i = 0; i < 4; i++) {
      before = f.transport.calls;
      f.sync->tick(t);
      CHECK(f.transport.calls == before + 1);
      CHECK(f.sync->status().state == SyncState::BACKOFF);
      CHECK(f.sync->status().failures == (uint8_t)(i + 1));
      CHECK(strcmp(f.sync->status().lastError, "tls_timeout") == 0);
      CHECK(f.sync->status().nextAttemptAt == t + expectedDelays[i]);
      t += 3600u * 1000u;
    }
    f.sync->tick(t);  // 5th failure: 30 s << 5, still under the cap
    CHECK(f.sync->status().nextAttemptAt - t <= SYNC_BACKOFF_MAX_MS);

    // ---- manual check-now bypasses backoff + defer + poll window ----
    f.transport.nextStatus = 200;
    f.transport.nextBody = "{\"config\":null}";
    f.sync->setUserActive(t);
    f.sync->requestCheckNow(t);
    before = f.transport.calls;
    f.sync->tick(t);
    CHECK(f.transport.calls == before + 1);
    CHECK(f.sync->status().failures == 0);

    // ---- user activity defers AUTO syncs (server cadence 60 s) ----
    Fixture f6;
    f6.pairOk(T0);
    f6.transport.nextStatus = 200;
    f6.transport.nextBody = "{\"config\":null,\"pollAfterSeconds\":60}";
    f6.sync->requestCheckNow(T0 + 1000);
    f6.sync->tick(T0 + 1000);
    CHECK(f6.sync->status().lastSyncAt == T0 + 1000);
    const uint32_t due6 = T0 + 1000 + SYNC_POLL_MIN_MS;
    f6.transport.nextBody = "{\"config\":null}";
    f6.sync->setUserActive(due6);  // user touches the robot right then
    int before6 = f6.transport.calls;
    f6.sync->tick(due6);  // due, but deferred
    CHECK(f6.transport.calls == before6);
    CHECK(f6.sync->status().lastSyncAt == T0 + 1000);
    f6.sync->tick(due6 + SYNC_ACTIVE_DEFER_MS + 1);  // activity expired
    CHECK(f6.transport.calls == before6 + 1);
    CHECK(f6.sync->status().lastSyncAt == due6 + SYNC_ACTIVE_DEFER_MS + 1);

    // ---- 401 revokes the token and requires a fresh code ----
    f.transport.nextStatus = 401;
    f.transport.nextBody = "{\"error\":\"token_revoked\"}";
    before = f.transport.calls;
    f.sync->tick(f.sync->status().nextAttemptAt);
    CHECK(f.transport.calls == before + 1);
    CHECK(!f.store.loadToken(tok));
    CHECK(!f.sync->status().paired);
    CHECK(f.sync->status().state == SyncState::NEEDS_PAIRING);
    CHECK(strcmp(f.sync->status().lastError, "token_revoked") == 0);
    before = f.transport.calls;
    f.sync->tick(f.sync->status().nextAttemptAt + 60000);
    CHECK(f.transport.calls == before);  // no code: never spams

    // ---- pair failure paths ----
    Fixture f2;
    f2.transport.nextStatus = 409;
    f2.transport.nextBody = "{\"error\":\"pairing_code_used\"}";
    f2.sync->startPairing("AAA222", T0);
    f2.sync->tick(T0);
    CHECK(f2.transport.calls == 1);
    CHECK(!f2.sync->status().paired);
    CHECK(f2.sync->status().state == SyncState::BACKOFF);
    CHECK(f2.sync->status().failures == 1);
    // missing token in a 200 body
    f2.transport.nextStatus = 200;
    f2.transport.nextBody = "{\"serverTime\":1}";
    f2.sync->requestCheckNow(T0 + 20);
    f2.sync->tick(T0 + 20);
    CHECK(!f2.sync->status().paired);
    CHECK(strcmp(f2.sync->status().lastError, "missing_token") == 0);
    // bad config in pair response fails the pair
    char badPair[512];
    snprintf(badPair, sizeof(badPair),
             "{\"token\":\"%s\",\"config\":{\"schemaVersion\":1,"
             "\"configVersion\":1,\"theme\":\"unknown\"}}",
             VALID_TOKEN);
    f2.transport.nextBody = badPair;
    f2.sync->requestCheckNow(T0 + 30);
    f2.sync->tick(T0 + 30);
    CHECK(!f2.sync->status().paired);
    CHECK(strcmp(f2.sync->status().lastError, "bad_field") == 0);
    // overlong / empty pairing codes are refused locally (no request)
    before = f2.transport.calls;
    f2.sync->startPairing("TOOLONGCODE7", T0 + 40);
    f2.sync->tick(T0 + 40);
    CHECK(f2.transport.calls == before);
    f2.sync->startPairing("", T0 + 41);
    f2.sync->tick(T0 + 41);
    CHECK(f2.transport.calls == before);

    // ---- apply-error reporting: sent once, cleared on success ----
    Fixture f3;
    f3.pairOk(T0);
    f3.sync->notifyApplyError("theme_apply_failed");
    f3.transport.nextBody = "{\"config\":null}";
    f3.transport.nextStatus = 200;
    f3.sync->requestCheckNow(T0 + 1000);
    f3.sync->tick(T0 + 1000);
    CHECK(strstr(f3.transport.lastBody, "\"error\":\"theme_apply_failed\"") !=
          nullptr);
    f3.sync->requestCheckNow(T0 + 2000);
    f3.sync->tick(T0 + 2000);
    CHECK(strstr(f3.transport.lastBody, "\"error\":null") != nullptr);

    // ---- pollAfterSeconds clamping ----
    Fixture f4;
    f4.pairOk(T0);
    f4.transport.nextStatus = 200;
    f4.transport.nextBody = "{\"config\":null,\"pollAfterSeconds\":5}";
    f4.sync->requestCheckNow(T0 + 1000);
    f4.sync->tick(T0 + 1000);
    CHECK(f4.sync->status().nextAttemptAt == T0 + 1000 + SYNC_POLL_MIN_MS);
    f4.transport.nextBody = "{\"config\":null,\"pollAfterSeconds\":1000000}";
    f4.sync->requestCheckNow(T0 + 2000);
    f4.sync->tick(T0 + 2000);
    CHECK(f4.sync->status().nextAttemptAt == T0 + 2000 + SYNC_POLL_MAX_MS);

    // ---- begin() restores persisted state (reboot path) ----
    Fixture f5;
    f5.pairOk(T0);
    EraSync reboot(&f5.transport, &f5.store, &f5.sink, &f5.stats, "0.4.0");
    reboot.begin(90000);
    CHECK(reboot.status().paired);
    CHECK(reboot.status().state == SyncState::ONLINE);
    CHECK(reboot.status().appliedConfigVersion == 7);
    f5.transport.nextStatus = 200;
    f5.transport.nextBody = "{\"config\":null}";
    reboot.setLinkUp(true);  // fresh instance: report the station link
    reboot.tick(90000 + SYNC_POLL_MS);
    CHECK(strstr(f5.transport.lastBody, "\"appliedConfigVersion\":7") !=
          nullptr);

    // ---- link down: no requests, state shows NEEDS_WIFI ----
    f5.sync->setLinkUp(false);
    before = f5.transport.calls;
    f5.sync->tick(90000 + 2 * SYNC_POLL_MS);
    CHECK(f5.transport.calls == before);
    CHECK(f5.sync->status().state == SyncState::NEEDS_WIFI);
  }
}
