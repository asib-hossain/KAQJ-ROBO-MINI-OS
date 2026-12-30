// ============================================================
// clock_model.cpp — software clock implementation
//
// Civil-calendar conversion (Howard Hinnant, public domain):
// days_from_civil / civil_from_days. 32-bit unsigned epoch (safe to
// year 2106).
// ============================================================
#include "os_core/clock_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace os {

namespace {

// Days since 1970-01-01 for a civil date (Hinnant).
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t ce = (y >= 0 ? y : y - 399) / 400;  // Hinnant epoch index
  const unsigned yoe = (unsigned)(y - ce * 400);             // [0, 399]
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return ce * 146097 + (int64_t)doe - 719468;
}

// Civil date from days since epoch (Hinnant).
void civilFromDays(int64_t z, int* y, unsigned* m, unsigned* d) {
  z += 719468;
  const int64_t ce = (z >= 0 ? z : z - 146096) / 146097;  // Hinnant epoch index
  const unsigned doe = (unsigned)(z - ce * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t yy = (int64_t)yoe + ce * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  *d = (unsigned)(doy - (153 * mp + 2) / 5 + 1);
  *m = (unsigned)(mp + (mp < 10 ? 3 : -9));
  *y = (int)(yy + (*m <= 2));
}

int monthFromName(const char* s) {
  static const char* names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  for (int i = 0; i < 12; i++) {
    if (strncmp(s, names[i], 3) == 0) return i + 1;
  }
  return 0;
}

}  // namespace

void ClockModel::begin(uint32_t epochNow, uint32_t millisNow) {
  setEpoch(epochNow, millisNow);
}

void ClockModel::setEpoch(uint32_t epoch, uint32_t millisNow) {
  epochBase_ = epoch;
  millisBase_ = millisNow;
}

uint32_t ClockModel::epoch(uint32_t millisNow) const {
  return epochBase_ + (millisNow - millisBase_) / 1000;
}

Civil ClockModel::civilFromEpoch(uint32_t epoch) {
  const int64_t days = epoch / 86400;
  const uint32_t secs = epoch % 86400;
  Civil c{};
  int y = 0;
  unsigned m = 0, d = 0;
  civilFromDays(days, &y, &m, &d);
  c.year = y;
  c.month = (int)m;
  c.day = (int)d;
  c.hour = (int)(secs / 3600);
  c.minute = (int)((secs % 3600) / 60);
  c.second = (int)(secs % 60);
  // 1970-01-01 was a Thursday (weekday 4).
  c.weekday = (int)((days + 4) % 7);
  if (c.weekday < 0) c.weekday += 7;
  return c;
}

void ClockModel::formatTime(const Civil& c, char out[11]) {
  snprintf(out, 11, "%02d:%02d:%02d", c.hour, c.minute, c.second);
}

void ClockModel::formatDate(const Civil& c, char out[11]) {
  snprintf(out, 11, "%04d-%02d-%02d", c.year, c.month, c.day);
}

uint32_t ClockModel::buildTimeToEpoch(const char* date, const char* time) {
  // __DATE__ = "Mmm dd yyyy" (day may be space-padded)
  // __TIME__ = "hh:mm:ss"
  if (date == nullptr || time == nullptr || strlen(date) < 11 ||
      strlen(time) < 8)
    return 0;

  char mon[4] = {0};
  memcpy(mon, date, 3);
  const int month = monthFromName(mon);
  const int day = atoi(date + 4);
  const int year = atoi(date + 7);
  const int hour = atoi(time);
  const int minute = atoi(time + 3);
  const int second = atoi(time + 6);
  if (month == 0 || year < 1970) return 0;

  const int64_t days = daysFromCivil(year, (unsigned)month, (unsigned)day);
  const int64_t secs = days * 86400 + hour * 3600 + minute * 60 + second;
  return (uint32_t)(secs < 0 ? 0 : secs);
}

}  // namespace os
