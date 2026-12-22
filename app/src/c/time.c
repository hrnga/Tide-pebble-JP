// Japan-time helpers (see app.h): the watch's "now" is UTC + 9 h whatever its time zone setting.
#include "app.h"

#define JST_2000_UNIX 946652400  // 2000-01-01 00:00 JST as unix time

const char *const TIDE_NAMES[5] = { "大潮", "中潮", "小潮", "長潮", "若潮" };
const char *const WEEKDAYS[7] = { "日", "月", "火", "水", "木", "金", "土" };

int32_t now_jst_min(void) {
  return (int32_t)((time(NULL) - JST_2000_UNIX) / 60);
}

int32_t today_jst_day(void) {
  return now_jst_min() / MIN_PER_DAY;
}

int day_of_week(int32_t day) {
  return (int)((day + 6) % 7);  // 2000-01-01 was a Saturday
}

// Civil date from days since 1970-01-01 (Howard Hinnant's algorithm).
void day_month_mday(int32_t day, int *month, int *mday) {
  int32_t z = day + 10957 + 719468;
  int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  int32_t doe = z - era * 146097;
  int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int32_t mp = (5 * doy + 2) / 153;
  *mday = (int)(doy - (153 * mp + 2) / 5 + 1);
  *month = (int)(mp < 10 ? mp + 3 : mp - 9);
}

void format_hm(char *buf, size_t size, int minute_of_day, bool use_clock_style) {
  minute_of_day = ((minute_of_day % MIN_PER_DAY) + MIN_PER_DAY) % MIN_PER_DAY;
  int h = minute_of_day / 60;
  int m = minute_of_day % 60;
  if (use_clock_style && !clock_is_24h_style()) {
    h = h % 12;
    if (h == 0) h = 12;
  }
  snprintf(buf, size, "%d:%02d", h, m);
}
