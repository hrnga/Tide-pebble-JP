// Tide Pebble JP — shared types and module interfaces.
//
// Time: everything is Japan time (JST, UTC+9), independent of the watch's time zone setting.
// A point in time is "jst minutes": minutes since 2000-01-01 00:00 JST; a day is days since that
// date (jst minutes / 1440). The phone sends data in the same units (pkjs/day_record.js).
#pragma once
#include <pebble.h>

#define APP_VERSION "v0.1.2"

#define MIN_PER_DAY 1440
#define DAY_POINTS 145          // heights every 10 minutes, 00:00 … 24:00
#define DAY_MAX_EVENTS 8
#define WINDOW_DAYS 3           // days kept on the watch either side of today
#define REMOTE_DAYS 30          // days reachable through the phone either side of today
#define NO_VALUE INT16_MIN

// ---- data -----------------------------------------------------------------------------------

typedef struct {
  uint16_t minute;              // after 00:00 JST of the day
  int16_t h;                    // cm above the tide-table datum
  bool high;
} TideEvent;

typedef struct {
  uint16_t day;
  uint8_t name;                 // 0 大潮 1 中潮 2 小潮 3 長潮 4 若潮
  uint16_t sunrise;             // minutes after 00:00 JST
  uint16_t sunset;
  int16_t h[DAY_POINTS];        // cm
  uint8_t n_events;
  TideEvent ev[DAY_MAX_EVENTS];
} DayData;

typedef struct {
  bool valid;
  char id[3];
  int16_t axis_lo;              // cm
  int16_t axis_hi;
  uint16_t dist_km;             // 0xFFFF = unknown
  char name[32];                // romanized name
} StationInfo;

typedef struct {
  uint8_t start_view;           // 0 one day, 1 time span
  uint8_t span_past;            // hours
  uint8_t span_future;          // hours
  uint16_t drag_return_s;       // seconds until a drag reading returns to now
  uint8_t slack_min;            // ± minutes around high/low shown as 潮止まり
  bool show_bar;
  bool show_wave;
  bool show_temp;
  uint8_t backlight_s;          // keep the backlight on this long at launch; 0 = watch setting
} Config;

typedef struct {
  bool valid;
  int16_t wave_cm;              // NO_VALUE = unavailable
  int16_t temp_10;              // tenths of °C, NO_VALUE = unavailable
  uint32_t fetched;             // unix time
} Marine;

// ---- time.c ---------------------------------------------------------------------------------
int32_t now_jst_min(void);
int32_t today_jst_day(void);
// Day of week 0 = Sunday for a jst day.
int day_of_week(int32_t day);
// Month and day of month for a jst day.
void day_month_mday(int32_t day, int *month, int *mday);
// "9:41" / "21:41" (or 12-hour per the watch setting); minute of day.
void format_hm(char *buf, size_t size, int minute_of_day, bool use_clock_style);

// ---- store.c --------------------------------------------------------------------------------
void store_init(void);
bool store_get_day(int32_t day, DayData *out);
bool store_has_day(int32_t day);
void store_put_day(const uint8_t *bytes, size_t len);
// Height (cm) at a jst minute, false when no data covers it.
bool store_height_at(int32_t t, int16_t *out);
// Up to max high/low waters at or after t (searching today … +WINDOW_DAYS), returns count.
int store_events_after(int32_t t, TideEvent *out, int32_t *out_t, int max);
// The high/low water just before t, false if none.
bool store_event_before(int32_t t, TideEvent *out, int32_t *out_t);
int store_days_in_window(void);
const StationInfo *store_station(void);
void store_set_station(const uint8_t *bytes, size_t len);
const Config *store_config(void);
void store_set_config(const uint8_t *bytes, size_t len);
const Marine *store_marine(void);
void store_set_marine(const uint8_t *bytes, size_t len);
int store_text_size(void);
void store_set_text_size(int size);

// ---- comm.c ---------------------------------------------------------------------------------
enum {
  STATUS_DONE = 0,
  STATUS_CALCULATING = 1,
  STATUS_UPDATING = 2,
  STATUS_NO_STATION = 3,
  STATUS_DAY_UNAVAILABLE = 4,
};
enum {
  COMM_EVENT_DAY = 1,
  COMM_EVENT_STATION,
  COMM_EVENT_CONFIG,
  COMM_EVENT_MARINE,
  COMM_EVENT_STATUS,
  COMM_EVENT_REQUEST_FAILED,
};
typedef void (*CommHandler)(int event);
void comm_init(CommHandler handler);
void comm_request_day(int32_t day);
bool comm_request_pending(int32_t day);
bool comm_phone_connected(void);
int comm_status(void);
bool comm_ever_received(void);

// ---- fonts.c --------------------------------------------------------------------------------
// Font roles; their pixel size depends on the text size step (0 standard, 1 large, 2 extra large).
typedef enum {
  FR_HEADER,        // 14  header left lines
  FR_CLOCK,         // 24  header clock (30 does not fit beside "12/20(日) 若潮")
  FR_EVENT,         // 12/16/20  high/low times in the graph
  FR_TICK,          // 10/12/14  axis numbers
  FR_SUN,           // 12/14/16  sunrise/sunset line, marine line
  FR_STATION,       // 12  station name
  FR_NOW_LEVEL,     // 40  B: level
  FR_NOW_SUB,       // 15  B: labels, rate
  FR_NOW_EVENT,     // 17/20/24  B: next high/low
  FR_NOW_SMALL,     // 12/14/16  B: time left
  FR_MESSAGE,       // 17  status messages
  FR_COUNT
} FontRole;
void fonts_init(void);
void fonts_deinit(void);
GFont font_get(FontRole role);
int font_px(FontRole role);
void fonts_set_size_step(int step);

// ---- draw helpers (graph.c) -----------------------------------------------------------------
// Draws text left-aligned at (x, y); returns its width.
int draw_text(GContext *ctx, const char *text, GFont font, GColor color, int x, int y);
int text_width(const char *text, GFont font);
void draw_text_outlined(GContext *ctx, const char *text, GFont font, GColor color, GColor outline, GRect box);

typedef struct {
  int32_t start;    // jst minute at the left edge
  int32_t end;      // jst minute at the right edge
  int32_t now;      // jst minute of now, or INT32_MIN to hide the now line
  int32_t cursor;   // jst minute of the drag cursor, or INT32_MIN
  bool day_ticks;   // ticks 0 6 12 18 24 (one-day view)
} GraphSpec;
void graph_draw(GContext *ctx, GRect frame, const GraphSpec *spec);
// x pixel ↔ jst minute inside a graph frame (plot area excludes the axis label column).
GRect graph_plot_rect(GRect frame);
int32_t graph_x_to_min(GRect frame, const GraphSpec *spec, int x);

// ---- windows --------------------------------------------------------------------------------
void day_window_push(void);
void day_window_on_comm(int event);
void day_window_on_tick(void);
void day_window_go_home(void);
void now_window_push(void);
void now_window_on_comm(int event);
void now_window_on_tick(void);
bool now_window_visible(void);

// ---- whats_new.c ---------------------------------------------------------------------------
void whats_new_show_if_needed(void);

// ---- glance.c -------------------------------------------------------------------------------
void glance_update(void);

// ---- text ----------------------------------------------------------------------------------
extern const char *const TIDE_NAMES[5];
extern const char *const WEEKDAYS[7];
