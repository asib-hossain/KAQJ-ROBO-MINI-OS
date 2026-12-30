// ============================================================
// json_lite.cpp — bounded flat-JSON scanner implementation
//
// Single-pass recursive-descent scanner over a bounded buffer. No
// heap, no library dependencies; bracket nesting is capped (MAX_DEPTH)
// so the C stack stays flat — safe to run next to the OS loop.
// ============================================================
#include "net/json_lite.h"

#include <stdio.h>
#include <string.h>

namespace net {
namespace json {

namespace {

bool isWs(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

}  // namespace

void LiteJson::reset() { count_ = 0; }

bool LiteJson::fail() { return false; }

bool LiteJson::has(const char* path) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(entries_[i].path, path) == 0) return true;
  }
  return false;
}

json::Type LiteJson::typeOf(const char* path) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(entries_[i].path, path) == 0) return entries_[i].type;
  }
  return json::Type::NIL;
}

bool LiteJson::getString(const char* path, char* out, size_t outLen) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(entries_[i].path, path) == 0) {
      if (entries_[i].type != json::Type::STR) return false;
      snprintf(out, outLen, "%s", entries_[i].strVal);
      return true;
    }
  }
  return false;
}

bool LiteJson::getBool(const char* path, bool* out) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(entries_[i].path, path) == 0) {
      if (entries_[i].type != json::Type::BOOL) return false;
      *out = entries_[i].boolVal;
      return true;
    }
  }
  return false;
}

bool LiteJson::getInt(const char* path, long* out) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(entries_[i].path, path) == 0) {
      if (entries_[i].type != json::Type::NUM) return false;
      *out = entries_[i].numVal;
      return true;
    }
  }
  return false;
}

bool LiteJson::addEntry(const char* path, Type t, bool b, long n,
                        const char* s) {
  if (count_ >= MAX_ENTRIES) return fail();
  if (strlen(path) >= MAX_PATH) return fail();
  Entry& e = entries_[count_];
  snprintf(e.path, sizeof(e.path), "%s", path);
  e.type = t;
  e.boolVal = b;
  e.numVal = n;
  e.strVal[0] = '\0';
  if (s != nullptr) {
    if (strlen(s) >= MAX_VALUE) return fail();
    snprintf(e.strVal, sizeof(e.strVal), "%s", s);
  }
  count_++;
  return true;
}

bool LiteJson::skipWs() {
  while (p_ < end_ && isWs(*p_)) p_++;
  return true;
}

bool LiteJson::parseString(char* out, size_t outLen) {
  if (p_ >= end_ || *p_ != '"') return fail();
  p_++;
  size_t o = 0;
  while (p_ < end_) {
    char c = *p_++;
    if (c == '"') {
      out[o] = '\0';
      return true;
    }
    if (c == '\\') {
      if (p_ >= end_) return fail();
      char esc = *p_++;
      switch (esc) {
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'n': c = '\n'; break;
        case 'r': c = '\r'; break;
        case 't': c = '\t'; break;
        case 'u': return fail();  // \uXXXX not needed for this API
        default: return fail();
      }
    }
    if (o + 1 >= outLen) return fail();
    out[o++] = c;
  }
  return fail();  // unterminated
}

bool LiteJson::parseValue(const char* path) {
  if (p_ >= end_) return fail();
  char c = *p_;
  if (c == '"') {
    char val[MAX_VALUE];
    if (!parseString(val, sizeof(val))) return false;
    return addEntry(path, Type::STR, false, 0, val);
  }
  if (c == '{') return parseObject(path);
  if (c == '[') return parseArray(path);
  size_t remain = (size_t)(end_ - p_);
  if (strncmp(p_, "true", remain < 4 ? remain : 4) == 0 && remain >= 4) {
    p_ += 4;
    return addEntry(path, Type::BOOL, true, 0, nullptr);
  }
  if (strncmp(p_, "false", remain < 5 ? remain : 5) == 0 && remain >= 5) {
    p_ += 5;
    return addEntry(path, Type::BOOL, false, 0, nullptr);
  }
  if (strncmp(p_, "null", remain < 4 ? remain : 4) == 0 && remain >= 4) {
    p_ += 4;
    return addEntry(path, Type::NIL, false, 0, nullptr);
  }
  // number (integers only; this API never sends floats/exponents, and a
  // silent partial read would misparse other producers' values)
  bool neg = false;
  if (*p_ == '-') {
    neg = true;
    p_++;
    if (p_ >= end_) return fail();
  }
  if (*p_ < '0' || *p_ > '9') return fail();
  long v = 0;
  while (p_ < end_ && *p_ >= '0' && *p_ <= '9') {
    v = v * 10 + (*p_ - '0');
    p_++;
  }
  if (p_ < end_ && (*p_ == '.' || *p_ == 'e' || *p_ == 'E')) return fail();
  return addEntry(path, Type::NUM, false, neg ? -v : v, nullptr);
}

bool LiteJson::parseObject(const char* path) {
  depth_++;
  if (depth_ > (int)MAX_DEPTH) return fail();
  // Record the container itself (skipping the anonymous root) so
  // typeOf("config") can distinguish objects from null/missing.
  if (path[0] != '\0') {
    if (!addEntry(path, Type::OBJ, false, 0, nullptr)) return fail();
  }
  p_++;  // consume '{'
  skipWs();
  if (p_ < end_ && *p_ == '}') {
    p_++;
    depth_--;
    return true;
  }
  while (true) {
    skipWs();
    char key[MAX_PATH];
    if (!parseString(key, sizeof(key))) return false;
    // childPath is double-width so the join cannot truncate; overlong
    // paths are rejected later by addEntry's bound check.
    char childPath[MAX_PATH * 2 + 2];
    if (path[0] == '\0') {
      snprintf(childPath, sizeof(childPath), "%s", key);
    } else {
      snprintf(childPath, sizeof(childPath), "%s.%s", path, key);
    }
    skipWs();
    if (p_ >= end_ || *p_ != ':') return false;
    p_++;
    skipWs();
    if (!parseValue(childPath)) return false;
    skipWs();
    if (p_ >= end_) return false;
    if (*p_ == ',') {
      p_++;
      continue;
    }
    if (*p_ == '}') {
      p_++;
      depth_--;
      return true;
    }
    return fail();
  }
}

bool LiteJson::parseArray(const char* path) {
  depth_++;
  if (depth_ > (int)MAX_DEPTH) return fail();
  if (path[0] != '\0') {
    if (!addEntry(path, Type::ARR, false, 0, nullptr)) return fail();
  }
  p_++;  // consume '['
  skipWs();
  if (p_ < end_ && *p_ == ']') {
    p_++;
    depth_--;
    return true;
  }
  long idx = 0;
  while (true) {
    char idxStr[16];
    snprintf(idxStr, sizeof(idxStr), "%d", (int)idx);
    // double-width join: no truncation; overlong paths fail in addEntry
    char childPath[MAX_PATH * 2 + 2];
    if (path[0] == '\0') {
      snprintf(childPath, sizeof(childPath), "%s", idxStr);
    } else {
      snprintf(childPath, sizeof(childPath), "%s.%s", path, idxStr);
    }
    skipWs();
    if (!parseValue(childPath)) return false;
    idx++;
    skipWs();
    if (p_ >= end_) return false;
    if (*p_ == ',') {
      p_++;
      continue;
    }
    if (*p_ == ']') {
      p_++;
      depth_--;
      return true;
    }
    return fail();
  }
}

bool LiteJson::parse(const char* text, size_t len) {
  reset();
  depth_ = 0;
  if (text == nullptr || len == 0 || len > MAX_DOC) return false;
  p_ = text;
  end_ = text + len;
  skipWs();
  if (p_ >= end_ || *p_ != '{') return false;
  if (!parseObject("")) return false;
  skipWs();
  if (p_ != end_) return false;  // trailing garbage
  return true;
}

}  // namespace json
}  // namespace net
