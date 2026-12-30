// ============================================================
// era_config.h — remote Era configuration model (pure, Arduino-free)
//
// The single firmware-side definition of what the OOFROBOT website may
// configure on an Era robot. Only fields the firmware genuinely
// supports exist here — no GPIO, hardware-profile or firmware-update
// fields are representable. Mirrors lib/device/era-config.ts on the
// website (both sides' tests assert the same limits).
//
// Validation fails closed: any present-but-invalid field aborts the
// whole config and the caller keeps the previous configuration.
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "net/json_lite.h"

namespace net {

// The 25 Dasai Mochi expressions (0.5.0), in the owner-defined order —
// the ONLY face vocabulary the firmware can render (0.6.3: the old
// 14-emotion original-Era list was removed together with the original
// Era face engine). Mirrors facepack::DASAI_EXPRESSION_NAMES; host
// tests assert the tables are identical so the wire vocabulary can
// never drift from the artwork.
constexpr uint8_t ERA_FACE_PACK_COUNT = 25;
extern const char* const ERA_FACE_PACK_NAMES[ERA_FACE_PACK_COUNT];

constexpr uint8_t ERA_SCHEMA_VERSION = 1;
constexpr uint8_t ERA_CONTRAST_MIN = 40;
constexpr uint8_t ERA_CONTRAST_MAX = 255;
constexpr uint8_t ERA_CONTRAST_DEFAULT = 207;  // panel init value (0xCF)
constexpr size_t ERA_THEME_ID_MAX = 16;

// 0.5.0: optional Dasai Mochi face pack section. 0.6.3: the pack IS
// the face engine. The website's legacy `facePack.enabled` toggle
// ("original face vs pack") no longer selects anything — the firmware
// ignores it and always runs the pack — and the legacy `face.*`
// emotion fields are accepted but ignored (schema compatibility with
// configs saved before 0.6.3). `index` is validated against the exact
// 25-expression list mirrored from facepack/dasai_mochi.h; unknown
// names abort the whole config (fail closed, like every other field).
struct EraFacePackConfig {
  bool enabled = false;  // legacy selector: parsed, ignored (single engine)
  uint8_t index = 0;     // 0..24, order defined by the owner's selection
};

struct EraRemoteConfig {
  uint8_t schemaVersion = ERA_SCHEMA_VERSION;
  uint32_t configVersion = 0;       // server-assigned monotonic version
  EraFacePackConfig facePack;       // applied only when facePackSet
  bool facePackSet = false;         // true iff the JSON carried facePack
  char theme[ERA_THEME_ID_MAX] = "classic-dark";
  bool invert = false;              // derived from the resolved theme
  uint8_t contrast = ERA_CONTRAST_DEFAULT;
};

enum class ConfigStatus : uint8_t {
  OK = 0,
  MALFORMED,   // not valid JSON / wrong shape
  BAD_SCHEMA,  // schemaVersion missing or unsupported
  BAD_FIELD,   // a present field has an unsupported value or type
  TOO_LARGE,   // payload over the bounded limit
};

const char* configStatusName(ConfigStatus s);

// Face-pack expression name -> index (ERA_FACE_PACK_COUNT when
// unknown). Exact-match, lowercase; no locale tricks.
uint8_t eraFacePackIndex(const char* name);

// True when the id resolves to a real firmware theme (never the
// silent fallback — unknown ids must be rejected, not defaulted).
bool isSupportedTheme(const char* id);

// Fill *out from an already-parsed document. `prefix` is "" for a
// standalone config object or "config" for the sync envelope.
ConfigStatus eraConfigFromJson(const json::LiteJson& doc, const char* prefix,
                               EraRemoteConfig* out);

// Parse+validate a standalone config JSON body (bounded). On any error
// *out is left untouched — the caller keeps the last good config.
ConfigStatus parseEraConfig(const char* json, size_t len, EraRemoteConfig* out);

}  // namespace net
