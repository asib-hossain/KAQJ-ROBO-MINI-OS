// ============================================================
// era_https.cpp — HTTPS transport implementation (ESP-only)
//
// Device-initiated outbound HTTPS only (no inbound ports on the
// robot). Timeouts bound every phase; the response is size-capped so
// a hostile/misbehaving server cannot exhaust RAM.
// ============================================================
#include "era_https.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <NetworkClientSecure.h>
#include <WiFi.h>

#include "net/era_web.h"
#include "tls_root_ca.h"

namespace web {

namespace {
constexpr uint32_t CONNECT_TIMEOUT_MS = 8000;
constexpr uint32_t STREAM_TIMEOUT_MS = 8000;  // per read/write window
constexpr uint16_t HTTP_OK = 200;

// Case-insensitive needle search (strcasestr is a GNU extension that
// newlib does not expose by default).
const char* ciStrStr(const char* hay, const char* needle) {
  size_t n = strlen(needle);
  if (n == 0) return hay;
  for (; *hay != '\0'; hay++) {
    size_t i = 0;
    while (i < n && tolower((unsigned char)hay[i]) ==
                        tolower((unsigned char)needle[i])) {
      i++;
    }
    if (i == n) return hay;
  }
  return nullptr;
}
}  // namespace

HttpsTransport::HttpsTransport() {
  snprintf(host_, sizeof(host_), "%s", ERA_API_DEFAULT_HOST);
  port_ = ERA_API_DEFAULT_PORT;
  tls_ = ERA_API_USE_TLS;
}

void HttpsTransport::setHost(const char* host, uint16_t port, bool tls) {
  snprintf(host_, sizeof(host_), "%s",
           host != nullptr && host[0] != '\0' ? host : ERA_API_DEFAULT_HOST);
  port_ = port;
  tls_ = tls;
}

net::HttpResponse HttpsTransport::postJson(const char* path, const char* body,
                                           size_t bodyLen) {
  lastError_[0] = '\0';
  respLen_ = 0;
  bodyStart_ = nullptr;
  bodyLen_ = 0;

  NetworkClientSecure client;
  client.setTimeout(STREAM_TIMEOUT_MS / 1000);  // seconds granularity
  if (tls_) {
#if defined(ERA_WEB_TLS_INSECURE) && ERA_WEB_TLS_INSECURE
    client.setInsecure();  // LOCAL DEVELOPMENT ONLY (build-flag opt-in)
#else
    client.setCACert(TLS_ROOT_CA_PEM);
#endif
  }
  if (!client.connect(host_, port_, CONNECT_TIMEOUT_MS)) {
    snprintf(lastError_, sizeof(lastError_), "connect_failed");
    return net::HttpResponse{0, nullptr, 0};
  }

  // Request head + body (bodies are small, fixed-shape JSON envelopes).
  char head[320];
  snprintf(head, sizeof(head),
           "POST %s HTTP/1.1\r\n"
           "Host: %s\r\n"
           "Content-Type: application/json\r\n"
           "Content-Length: %u\r\n"
           "Connection: close\r\n"
           "\r\n",
           path, host_, (unsigned)bodyLen);
  size_t headLen = strlen(head);
  if (!client.write((const uint8_t*)head, headLen) ||
      !client.write((const uint8_t*)body, bodyLen)) {
    snprintf(lastError_, sizeof(lastError_), "write_failed");
    client.stop();
    return net::HttpResponse{0, nullptr, 0};
  }

  // Read the response up to RESP_MAX (chunk-tolerant: we only need the
  // status line + first body block; the API responds small JSON).
  uint32_t start = millis();
  while ((client.connected() || client.available()) &&
         respLen_ < sizeof(resp_) - 1) {
    int avail = client.available();
    if (avail > 0) {
      size_t room = sizeof(resp_) - 1 - respLen_;
      int n = client.read((uint8_t*)resp_ + respLen_,
                          (size_t)avail < room ? (size_t)avail : room);
      if (n < 0) break;
      respLen_ += (size_t)n;
      resp_[respLen_] = '\0';
      start = millis();  // data keeps flowing
      // Early exit once we have the body and it is complete enough:
      // parse Content-Length and stop after receiving it.
      if (bodyStart_ == nullptr) {
        char* sep = strstr(resp_, "\r\n\r\n");
        if (sep != nullptr) {
          bodyStart_ = sep + 4;
        }
      }
      if (bodyStart_ != nullptr) {
        const char* cl = ciStrStr(resp_, "content-length:");
        if (cl != nullptr) {
          long want = atol(cl + 15);
          size_t got = respLen_ - (size_t)(bodyStart_ - resp_);
          if (want >= 0 && got >= (size_t)want) break;
        }
      }
      continue;
    }
    if (millis() - start > STREAM_TIMEOUT_MS) break;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  client.stop();

  if (respLen_ == 0) {
    snprintf(lastError_, sizeof(lastError_), "read_failed");
    return net::HttpResponse{0, nullptr, 0};
  }
  resp_[respLen_] = '\0';

  // Status line: "HTTP/1.1 200 OK"
  int status = 0;
  if (strncmp(resp_, "HTTP/", 5) != 0 ||
      sscanf(resp_ + 9, "%d", &status) != 1) {
    snprintf(lastError_, sizeof(lastError_), "bad_status_line");
    return net::HttpResponse{0, nullptr, 0};
  }
  if (bodyStart_ == nullptr) {
    char* sep = strstr(resp_, "\r\n\r\n");
    bodyStart_ = sep != nullptr ? sep + 4 : resp_ + respLen_;
  }
  bodyLen_ = respLen_ - (size_t)(bodyStart_ - resp_);
  if (bodyLen_ > net::json::MAX_DOC) bodyLen_ = net::json::MAX_DOC;
  if (status == HTTP_OK && bodyLen_ == 0) {
    snprintf(lastError_, sizeof(lastError_), "empty_body");
    return net::HttpResponse{0, nullptr, 0};
  }
  return net::HttpResponse{status, bodyStart_, bodyLen_};
}

}  // namespace web
