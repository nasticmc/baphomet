#pragma once
#include <stdint.h>

namespace localtime_ui {
struct Civil {
  int year, month, day, hour, minute, weekday;  // Sunday is zero
};

// Local date and time for Unix seconds plus a fixed offset in minutes.
inline Civil civil(uint32_t t, int tz_minutes) {
  long long s = (long long)t + (long long)tz_minutes * 60;
  long long z = s / 86400;
  long long secs = s % 86400;
  if (secs < 0) {
    secs += 86400;
    z--;
  }
  Civil c;
  c.weekday = (int)(((z % 7) + 11) % 7);  // 1970-01-01 was a Thursday
  c.hour = (int)(secs / 3600);
  c.minute = (int)(secs / 60 % 60);
  z += 719468;
  const long long era = (z >= 0 ? z : z - 146096) / 146097;
  const long long doe = z - era * 146097;
  const long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const long long mp = (5 * doy + 2) / 153;
  c.day = (int)(doy - (153 * mp + 2) / 5 + 1);
  c.month = (int)(mp < 10 ? mp + 3 : mp - 9);
  c.year = (int)(yoe + era * 400 + (c.month <= 2 ? 1 : 0));
  return c;
}
}  // namespace localtime_ui
