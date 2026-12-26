// ============================================================
// test_clock.cpp — software clock model (offline, serial-synced)
// ============================================================
#include "os_core/clock_model.h"

#include "test_main.h"

void run_clock_tests() {
  // Known epochs (UTC):
  //   2026-01-01 00:00:00 = 1767225600 (Thursday)
  //   2024-02-29 12:34:56 = 1709210096 (leap day, Thursday)
  os::ClockModel c;
  c.begin(1767225600u, 1000000u);

  // Drift model: 1 s per 1000 ms.
  CHECK(c.epoch(1000000u) == 1767225600u);
  CHECK(c.epoch(1001000u) == 1767225601u);
  CHECK(c.epoch(1060000u) == 1767225660u);  // +60000 ms = +60 s

  // Resync.
  c.setEpoch(1709164800u, 500000u);
  CHECK(c.epoch(501000u) == 1709164801u);

  // Civil conversion: 2026-01-01 00:00:00, weekday Thursday (4).
  os::Civil c1 = os::ClockModel::civilFromEpoch(1767225600u);
  CHECK(c1.year == 2026 && c1.month == 1 && c1.day == 1);
  CHECK(c1.hour == 0 && c1.minute == 0 && c1.second == 0);
  CHECK(c1.weekday == 4);

  // Leap day + time of day.
  os::Civil c2 = os::ClockModel::civilFromEpoch(1709210096u);
  CHECK(c2.year == 2024 && c2.month == 2 && c2.day == 29);
  CHECK(c2.hour == 12 && c2.minute == 34 && c2.second == 56);
  CHECK(c2.weekday == 4);

  // Weekday edge: 1970-01-01 = Thursday.
  os::Civil c3 = os::ClockModel::civilFromEpoch(0u);
  CHECK(c3.year == 1970 && c3.month == 1 && c3.day == 1);
  CHECK(c3.weekday == 4);

  // Formatting.
  char buf[11];
  os::ClockModel::formatTime(c2, buf);
  CHECK(strcmp(buf, "12:34:56") == 0);
  os::ClockModel::formatDate(c2, buf);
  CHECK(strcmp(buf, "2024-02-29") == 0);

  // Build-time parsing (__DATE__ / __TIME__ forms).
  CHECK(os::ClockModel::buildTimeToEpoch("Jan 01 2026", "00:00:00") ==
        1767225600u);
  CHECK(os::ClockModel::buildTimeToEpoch("Feb 29 2024", "12:34:56") ==
        1709210096u);
  CHECK(os::ClockModel::buildTimeToEpoch("Bad 99 9999", "00:00:00") == 0u);
  CHECK(os::ClockModel::buildTimeToEpoch(nullptr, nullptr) == 0u);
}
