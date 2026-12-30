// ============================================================
// json_lite.h — bounded flat-JSON scanner (pure, Arduino-free)
//
// Purpose-built reader for the small, known-shape payloads of the
// OOFROBOT website device API (config / sync envelopes). It is NOT a
// general JSON library: fixed static pools, no heap, bounded depth,
// bounded document size. Malformed input fails closed (parse() false).
//
// Values are flattened to dotted paths ("face.startupEmotion",
// "config.contrast"), so callers never walk the tree. Arrays are
// flattened as "key.0", "key.1" — the device API uses none.
//
// Host-testable (same constraints as the other pure OS modules).
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace net {
namespace json {

enum class Type : uint8_t { NIL = 0, BOOL, NUM, STR, OBJ, ARR };

constexpr size_t MAX_ENTRIES = 40;   // flattened scalar entries
constexpr size_t MAX_PATH = 56;      // dotted path chars + NUL
constexpr size_t MAX_VALUE = 80;     // string value chars + NUL
constexpr size_t MAX_DEPTH = 6;      // nesting depth
constexpr size_t MAX_DOC = 2048;     // input bytes scanned

struct Entry {
  char path[MAX_PATH];
  Type type;
  bool boolVal;
  long numVal;
  char strVal[MAX_VALUE];
};

class LiteJson {
 public:
  // Parse a UTF-8 JSON object. Returns false on any malformed input
  // (unbalanced braces, unterminated strings, bad literals, trailing
  // garbage, oversize document) — the object is then left empty.
  bool parse(const char* text, size_t len);

  void reset();

  uint8_t entryCount() const { return count_; }
  bool has(const char* path) const;
  Type typeOf(const char* path) const;

  // Accessors are type-checked: a BOOL entry read as getInt() fails.
  bool getString(const char* path, char* out, size_t outLen) const;
  bool getBool(const char* path, bool* out) const;
  bool getInt(const char* path, long* out) const;

 private:
  // Bounded recursive-descent scanner state (private members keep the
  // pools encapsulated; depth is capped so the C stack stays flat).
  bool fail();
  bool skipWs();
  bool parseString(char* out, size_t outLen);
  bool parseValue(const char* path);
  bool parseObject(const char* path);
  bool parseArray(const char* path);
  bool addEntry(const char* path, Type t, bool b, long n, const char* s);

  Entry entries_[MAX_ENTRIES];
  uint8_t count_ = 0;
  const char* p_ = nullptr;
  const char* end_ = nullptr;
  int depth_ = 0;
};

}  // namespace json
}  // namespace net
