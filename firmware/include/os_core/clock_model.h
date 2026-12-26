// ============================================================
// clock_model.h — software clock (pure, host-testable)
//
// No RTC chip, no NTP, no internet: the clock is a soft model synced
// from the host via serial `time_set <unix_epoch>` and, before that,
// seeded from the firmware build timestamp. Pure civil-calendar math
// (Howard Hinnant's algorithm), deterministic and host-testable.
// ============================================================
#pragma once

#include <stdint.h>

namespace os {

struct Civil {
  int year;     // e.g. 2026
  int month;    // 1..12
  int day;      // 1..31
  int hour;     // 0..23
  int minute;   // 0..59
  int second;   // 0..59
  int weekday;  // 0=Sun..6=Sat
};

class ClockModel {
 public:
  void begin(uint32_t epochNow, uint32_t millisNow);
  void setEpoch(uint32_t epoch, uint32_t millisNow);

  // Current epoch given the caller's monotonic milliseconds.
  uint32_t epoch(uint32_t millisNow) const;

  // Civil breakdown of an epoch (UTC; a TZ offset can be applied by the
  // caller before formatting).
  static Civil civilFromEpoch(uint32_t epoch);

  // "HH:MM:SS" (11 bytes) and "YYYY-MM-DD" (11 bytes) helpers.
  static void formatTime(const Civil& c, char out[11]);
  static void formatDate(const Civil& c, char out[11]);

  // Parse __DATE__ "Mmm dd yyyy" + __TIME__ "hh:mm:ss" into an epoch.
  static uint32_t buildTimeToEpoch(const char* date, const char* time);

 private:
  uint32_t epochBase_;
  uint32_t millisBase_;
};

}  // namespace os
