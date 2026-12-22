// Watch-side storage: day records, station, settings, marine data, text size.
//
// Days within ±WINDOW_DAYS of today are kept in persistent storage, one key per day slot
// (day % 7). Days further away (fetched through the phone) are kept in RAM only until the app
// closes. Raw records are decoded on demand into a small cache.
#include "app.h"

#define P_STATION 1
#define P_CONFIG 2
#define P_TEXT_SIZE 3
#define P_MARINE 4
#define P_FORMAT 5
#define P_DAY_BASE 10
#define SLOTS (2 * WINDOW_DAYS + 1)
#define FORMAT_VERSION 1

#define REC_MAX 186
#define REC_HEADER 154
#define EXTRA_COUNT 8
#define CACHE_COUNT 4

typedef struct {
  bool used;
  uint8_t len;
  uint8_t bytes[REC_MAX];
} RawDay;

static StationInfo s_station;
static Config s_config;
static Marine s_marine;
static int s_text_size;
static RawDay s_extra[EXTRA_COUNT];
static int s_extra_next;
static DayData s_cache[CACHE_COUNT];
static bool s_cache_used[CACHE_COUNT];
static int s_cache_next;

static uint16_t prv_u16(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }
static int16_t prv_s16(const uint8_t *b) { return (int16_t)prv_u16(b); }

static void prv_default_config(void) {
  s_config = (Config) {
    .start_view = 0, .span_past = 6, .span_future = 17, .drag_return_s = 30, .slack_min = 30,
    .show_bar = false, .show_wave = false, .show_temp = false, .backlight_s = 0,
  };
}

static bool prv_decode_station(const uint8_t *b, size_t len, StationInfo *out) {
  if (len < 9) return false;
  memset(out, 0, sizeof(*out));
  out->id[0] = (char)b[0];
  out->id[1] = (char)b[1];
  out->axis_lo = prv_s16(b + 2);
  out->axis_hi = prv_s16(b + 4);
  out->dist_km = prv_u16(b + 6);
  size_t n = b[8];
  if (n > sizeof(out->name) - 1) n = sizeof(out->name) - 1;
  if (9 + n > len) return false;
  memcpy(out->name, b + 9, n);
  out->valid = out->axis_hi > out->axis_lo;
  return out->valid;
}

static bool prv_decode_config(const uint8_t *b, size_t len, Config *out) {
  if (len < 7) return false;
  out->start_view = b[0];
  out->span_past = b[1];
  out->span_future = b[2];
  out->drag_return_s = prv_u16(b + 3);
  out->slack_min = b[5];
  out->show_bar = (b[6] & 1) != 0;
  out->show_wave = (b[6] & 2) != 0;
  out->show_temp = (b[6] & 4) != 0;
  out->backlight_s = len >= 8 ? b[7] : 0;
  return true;
}

static bool prv_decode_marine(const uint8_t *b, size_t len, Marine *out) {
  if (len < 8) return false;
  uint16_t wave = prv_u16(b);
  out->wave_cm = wave == 0xFFFF ? NO_VALUE : (int16_t)wave;
  out->temp_10 = prv_s16(b + 2);
  out->fetched = (uint32_t)b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 24);
  out->valid = true;
  return true;
}

static bool prv_decode_day(const uint8_t *b, size_t len, DayData *out) {
  if (len < REC_HEADER) return false;
  out->day = prv_u16(b);
  out->name = b[2];
  out->sunrise = prv_u16(b + 3);
  out->sunset = prv_u16(b + 5);
  out->h[0] = prv_s16(b + 7);
  for (int i = 1; i < DAY_POINTS; i++) {
    out->h[i] = out->h[i - 1] + (int8_t)b[8 + i];
  }
  out->n_events = b[153];
  if (out->n_events > DAY_MAX_EVENTS || len < (size_t)(REC_HEADER + 4 * out->n_events)) return false;
  for (int k = 0; k < out->n_events; k++) {
    const uint8_t *e = b + REC_HEADER + 4 * k;
    uint16_t w = prv_u16(e);
    out->ev[k].minute = w & 0x7FFF;
    out->ev[k].high = (w & 0x8000) != 0;
    out->ev[k].h = prv_s16(e + 2);
  }
  return true;
}

static int prv_slot(int32_t day) {
  return (int)(day % SLOTS);
}

static bool prv_in_window(int32_t day) {
  int32_t today = today_jst_day();
  return day >= today - WINDOW_DAYS && day <= today + WINDOW_DAYS;
}

static void prv_clear_days(void) {
  for (int i = 0; i < SLOTS; i++) persist_delete(P_DAY_BASE + i);
  memset(s_extra, 0, sizeof(s_extra));
  memset(s_cache_used, 0, sizeof(s_cache_used));
}

void store_init(void) {
  prv_default_config();
  if (!persist_exists(P_FORMAT) || persist_read_int(P_FORMAT) != FORMAT_VERSION) {
    // Fresh install (or an older layout): start empty.
    for (int key = P_STATION; key < P_DAY_BASE + SLOTS; key++) persist_delete(key);
    persist_write_int(P_FORMAT, FORMAT_VERSION);
  }
  uint8_t buf[64];
  int n = persist_read_data(P_STATION, buf, sizeof(buf));
  if (n > 0) prv_decode_station(buf, n, &s_station);
  n = persist_read_data(P_CONFIG, buf, sizeof(buf));
  if (n > 0) prv_decode_config(buf, n, &s_config);
  n = persist_read_data(P_MARINE, buf, sizeof(buf));
  if (n > 0) prv_decode_marine(buf, n, &s_marine);
  s_text_size = persist_exists(P_TEXT_SIZE) ? persist_read_int(P_TEXT_SIZE) : 0;
  if (s_text_size < 0 || s_text_size > 2) s_text_size = 0;
}

static bool prv_read_raw(int32_t day, uint8_t *buf, int *len) {
  if (prv_in_window(day)) {
    int n = persist_read_data(P_DAY_BASE + prv_slot(day), buf, REC_MAX);
    if (n >= REC_HEADER && prv_u16(buf) == day) {
      *len = n;
      return true;
    }
  }
  for (int i = 0; i < EXTRA_COUNT; i++) {
    if (s_extra[i].used && prv_u16(s_extra[i].bytes) == day) {
      memcpy(buf, s_extra[i].bytes, s_extra[i].len);
      *len = s_extra[i].len;
      return true;
    }
  }
  return false;
}

static const DayData *prv_cached(int32_t day) {
  for (int i = 0; i < CACHE_COUNT; i++) {
    if (s_cache_used[i] && s_cache[i].day == day) return &s_cache[i];
  }
  uint8_t buf[REC_MAX];
  int len;
  if (!prv_read_raw(day, buf, &len)) return NULL;
  int slot = s_cache_next;
  s_cache_next = (s_cache_next + 1) % CACHE_COUNT;
  if (!prv_decode_day(buf, len, &s_cache[slot])) {
    s_cache_used[slot] = false;
    return NULL;
  }
  s_cache_used[slot] = true;
  return &s_cache[slot];
}

bool store_get_day(int32_t day, DayData *out) {
  const DayData *d = prv_cached(day);
  if (!d) return false;
  if (out) *out = *d;
  return true;
}

bool store_has_day(int32_t day) {
  return prv_cached(day) != NULL;
}

void store_put_day(const uint8_t *bytes, size_t len) {
  if (len < REC_HEADER || len > REC_MAX) return;
  int32_t day = prv_u16(bytes);
  if (prv_in_window(day)) {
    persist_write_data(P_DAY_BASE + prv_slot(day), bytes, len);
  } else {
    int slot = -1;
    for (int i = 0; i < EXTRA_COUNT; i++) {
      if (s_extra[i].used && prv_u16(s_extra[i].bytes) == day) slot = i;
    }
    if (slot < 0) {
      slot = s_extra_next;
      s_extra_next = (s_extra_next + 1) % EXTRA_COUNT;
    }
    s_extra[slot].used = true;
    s_extra[slot].len = (uint8_t)len;
    memcpy(s_extra[slot].bytes, bytes, len);
  }
  for (int i = 0; i < CACHE_COUNT; i++) {
    if (s_cache_used[i] && s_cache[i].day == day) s_cache_used[i] = false;
  }
}

bool store_height_at(int32_t t, int16_t *out) {
  int32_t day = t / MIN_PER_DAY;
  int32_t m = t - day * MIN_PER_DAY;
  const DayData *d = prv_cached(day);
  if (!d) return false;
  int i = m / 10;
  int f = m % 10;
  int a = d->h[i];
  int b = i + 1 < DAY_POINTS ? d->h[i + 1] : a;
  *out = (int16_t)(a + ((b - a) * f + (b >= a ? 5 : -5)) / 10);
  return true;
}

int store_events_after(int32_t t, TideEvent *out, int32_t *out_t, int max) {
  int count = 0;
  int32_t first = t / MIN_PER_DAY;
  for (int32_t day = first; day <= first + 2 && count < max; day++) {
    const DayData *d = prv_cached(day);
    if (!d) continue;
    for (int k = 0; k < d->n_events && count < max; k++) {
      int32_t et = day * MIN_PER_DAY + d->ev[k].minute;
      if (et >= t) {
        out[count] = d->ev[k];
        out_t[count] = et;
        count++;
      }
    }
  }
  return count;
}

bool store_event_before(int32_t t, TideEvent *out, int32_t *out_t) {
  int32_t first = t / MIN_PER_DAY;
  for (int32_t day = first; day >= first - 1; day--) {
    const DayData *d = prv_cached(day);
    if (!d) continue;
    for (int k = d->n_events - 1; k >= 0; k--) {
      int32_t et = day * MIN_PER_DAY + d->ev[k].minute;
      if (et < t) {
        *out = d->ev[k];
        *out_t = et;
        return true;
      }
    }
  }
  return false;
}

int store_days_in_window(void) {
  int32_t today = today_jst_day();
  int n = 0;
  for (int32_t d = today - WINDOW_DAYS; d <= today + WINDOW_DAYS; d++) {
    if (store_has_day(d)) n++;
  }
  return n;
}

const StationInfo *store_station(void) {
  return &s_station;
}

void store_set_station(const uint8_t *bytes, size_t len) {
  StationInfo next;
  if (!prv_decode_station(bytes, len, &next)) return;
  if (!s_station.valid || strcmp(next.id, s_station.id) != 0) prv_clear_days();
  s_station = next;
  persist_write_data(P_STATION, bytes, len);
}

const Config *store_config(void) {
  return &s_config;
}

void store_set_config(const uint8_t *bytes, size_t len) {
  if (prv_decode_config(bytes, len, &s_config)) persist_write_data(P_CONFIG, bytes, len);
}

const Marine *store_marine(void) {
  return &s_marine;
}

void store_set_marine(const uint8_t *bytes, size_t len) {
  if (prv_decode_marine(bytes, len, &s_marine)) persist_write_data(P_MARINE, bytes, len);
}

int store_text_size(void) {
  return s_text_size;
}

void store_set_text_size(int size) {
  s_text_size = size;
  persist_write_int(P_TEXT_SIZE, size);
}
