// ============================================================
// era_https.h — HTTPS transport for the device API (ESP-only)
//
// One blocking round trip per call (runs on the network task only):
// TLS via NetworkClientSecure, one raw HTTP/1.1 request, bounded
// response buffer. Default trust anchor: the embedded ISRG Root X1.
// -DERA_WEB_TLS_INSECURE=1 disables certificate validation for LOCAL
// development only — never for production builds.
// ============================================================
#pragma once

#include "net/era_sync.h"

namespace web {

class HttpsTransport : public net::WebTransport {
 public:
  HttpsTransport();

  net::HttpResponse postJson(const char* path, const char* body,
                             size_t bodyLen) override;
  const char* lastError() const override { return lastError_; }

  // Compile-time endpoint configuration (NVS override via the serial
  // CLI `webhost` for local testing).
  void setHost(const char* host, uint16_t port, bool tls);

 private:
  static constexpr size_t RESP_MAX = 4096;

  char host_[80] = {0};
  uint16_t port_ = 443;
  bool tls_ = true;
  char lastError_[32] = {0};
  char resp_[RESP_MAX];          // response scratch (task-owned)
  size_t respLen_ = 0;
  const char* bodyStart_ = nullptr;
  size_t bodyLen_ = 0;
};

}  // namespace web
