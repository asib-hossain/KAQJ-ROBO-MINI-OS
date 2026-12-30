// ============================================================
// era_config.cpp — remote Era configuration model implementation
//
// Pure module (host-tested). The website's lib/device/era-config.ts is
// the server-side mirror of these exact tables and limits; when a new
// emotion or theme is added to the firmware, both sides change together.
// ============================================================
#include "net/era_config.h"

#include <stdio.h>
#include <string.h>

#include "ui/theme.h"

namespace net {

// Order MUST match facepack::DASAI_EXPRESSION_NAMES and the DASAI_CLIPS
// table in facepack/dasai_mochi_data.cpp (verified by host tests). This
// is the owner-selected 25 — exactly these, none omitted re-added. It
// is the ONLY face vocabulary since 0.6.3 (single face engine).
const char* const ERA_FACE_PACK_NAMES[ERA_FACE_PACK_COUNT] = {
    "default",   "smile",  "laugh",   "love",    "smirk",
    "stars",     "angry",  "crying",  "sleepy",  "squint",
    "distracted", "look-left", "look-right", "look-down", "sneeze",
    "shrink",    "upside-down", "glitch", "music",  "sakura",
    "rainbow",   "police", "headlights", "revs",   "pong",
};

const char* configStatusName(ConfigStatus s) {
  switch (s) {
    case ConfigStatus::OK: return "ok";
    case ConfigStatus::MALFORMED: return "malformed";
    case ConfigStatus::BAD_SCHEMA: return "bad_schema";
    case ConfigStatus::BAD_FIELD: return "bad_field";
    case ConfigStatus::TOO_LARGE: return "too_large";
  }
  return "unknown";
}

uint8_t eraFacePackIndex(const char* name) {
  if (name == nullptr) return ERA_FACE_PACK_COUNT;
  for (uint8_t i = 0; i < ERA_FACE_PACK_COUNT; i++) {
    if (strcmp(ERA_FACE_PACK_NAMES[i], name) == 0) return i;
  }
  return ERA_FACE_PACK_COUNT;
}

bool isSupportedTheme(const char* id) {
  if (id == nullptr || id[0] == '\0') return false;
  // resolveTheme() silently falls back to the default for unknown ids;
  // a supported id resolves to ITSELF. Comparing rejects unknown ids
  // instead of quietly applying the default theme.
  const ui::Theme* t = ui::resolveTheme(id);
  return t != nullptr && strcmp(t->id, id) == 0;
}

namespace {

// (readEmotion was removed in 0.6.3 together with the original Era
// face engine — the legacy face.* config fields are simply ignored.)

}  // namespace

ConfigStatus eraConfigFromJson(const json::LiteJson& doc, const char* prefix,
                               EraRemoteConfig* out) {
  char path[json::MAX_PATH];

  // schemaVersion (required, exact)
  snprintf(path, sizeof(path), "%sschemaVersion", prefix);
  long schema = 0;
  if (!doc.has(path)) return ConfigStatus::BAD_SCHEMA;
  if (!doc.getInt(path, &schema)) return ConfigStatus::BAD_SCHEMA;
  if (schema != (long)ERA_SCHEMA_VERSION) return ConfigStatus::BAD_SCHEMA;

  // configVersion (required, >= 1, server-assigned monotonic)
  snprintf(path, sizeof(path), "%sconfigVersion", prefix);
  long version = 0;
  if (!doc.has(path)) return ConfigStatus::BAD_FIELD;
  if (!doc.getInt(path, &version)) return ConfigStatus::BAD_FIELD;
  if (version < 1) return ConfigStatus::BAD_FIELD;

  EraRemoteConfig cfg = *out;  // start from the caller's defaults
  cfg.schemaVersion = (uint8_t)schema;
  cfg.configVersion = (uint32_t)version;

  // face.* (legacy, 0.6.3): the old original-Era emotion fields are
  // parsed no longer — they are simply IGNORED. Old saved configs and
  // dashboards that still send face.startupEmotion / face.idleEmotion
  // / face.autoEmotions stay compatible (no abort); the fields cannot
  // select anything because the original Era face engine was removed.

  // theme (required by the schema; unknown ids are rejected, never
  // silently defaulted)
  snprintf(path, sizeof(path), "%stheme", prefix);
  char theme[ERA_THEME_ID_MAX + 8];
  if (!doc.has(path)) return ConfigStatus::BAD_FIELD;
  if (!doc.getString(path, theme, sizeof(theme))) return ConfigStatus::BAD_FIELD;
  if (!isSupportedTheme(theme)) return ConfigStatus::BAD_FIELD;
  size_t themeLen = strlen(theme);
  if (themeLen >= ERA_THEME_ID_MAX) return ConfigStatus::BAD_FIELD;
  memcpy(cfg.theme, theme, themeLen + 1);
  cfg.invert = ui::resolveTheme(cfg.theme)->invert;

  // contrast (optional; clamped into the safe range)
  snprintf(path, sizeof(path), "%scontrast", prefix);
  if (doc.has(path)) {
    long c = 0;
    if (!doc.getInt(path, &c)) return ConfigStatus::BAD_FIELD;
    if (c < (long)ERA_CONTRAST_MIN) c = ERA_CONTRAST_MIN;
    if (c > (long)ERA_CONTRAST_MAX) c = ERA_CONTRAST_MAX;
    cfg.contrast = (uint8_t)c;
  }

  // ---- 0.5.0 facePack (optional object; additive, visual-only) ----
  // Absent -> cfg.facePackSet stays false: the on-device selection is
  // untouched (0.4.0 configs and configs saved by dashboards without
  // the face pack UI keep working unchanged). Present-but-invalid
  // aborts the WHOLE config (fail closed, like every other field).
  snprintf(path, sizeof(path), "%sfacePack", prefix);
  if (doc.has(path)) {
    if (doc.typeOf(path) != json::Type::OBJ) return ConfigStatus::BAD_FIELD;
    cfg.facePackSet = true;

    snprintf(path, sizeof(path), "%sfacePack.enabled", prefix);
    if (!doc.has(path)) return ConfigStatus::BAD_FIELD;  // required
    bool packOn = false;
    if (!doc.getBool(path, &packOn)) return ConfigStatus::BAD_FIELD;
    cfg.facePack.enabled = packOn;

    snprintf(path, sizeof(path), "%sfacePack.expression", prefix);
    if (!doc.has(path)) return ConfigStatus::BAD_FIELD;  // required
    char expr[32];
    if (!doc.getString(path, expr, sizeof(expr))) {
      return ConfigStatus::BAD_FIELD;
    }
    const uint8_t packIdx = eraFacePackIndex(expr);
    if (packIdx >= ERA_FACE_PACK_COUNT) {
      return ConfigStatus::BAD_FIELD;  // unsupported expression — never render
    }
    cfg.facePack.index = packIdx;
  }

  *out = cfg;
  return ConfigStatus::OK;
}

ConfigStatus parseEraConfig(const char* json, size_t len,
                            EraRemoteConfig* out) {
  json::LiteJson doc;
  if (len > json::MAX_DOC) return ConfigStatus::TOO_LARGE;
  if (!doc.parse(json, len)) return ConfigStatus::MALFORMED;
  EraRemoteConfig cfg = *out;  // preserve defaults / previous values
  ConfigStatus s = eraConfigFromJson(doc, "", &cfg);
  if (s != ConfigStatus::OK) return s;
  *out = cfg;
  return ConfigStatus::OK;
}

}  // namespace net
