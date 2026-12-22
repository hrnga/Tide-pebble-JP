// Main screen: one-day view (A) and time-span view (A'), with buttons and touch
// (spec: 時計UI仕様 / 時計画面仕様).
#include "app.h"

#define SCREEN_W 200
#define HEADER_H 44
#define GRAPH_TOP 46
#define STATION_Y 211
// Sunrise/sunset row sits just above the station row; its height follows the text size step,
// and the graph (with its tick labels) takes the rest. Standard size: plot 46–186, sun row 196.
#define SUN_Y (STATION_Y - font_px(FR_SUN) - 3)
#define GRAPH_FRAME_H (SUN_Y - GRAPH_TOP)
#define EDGE_W 30
#define CLOCK_LEFT 132      // left edge of a 4-digit 24 px clock
#define DRAG_START_PX 8
#define TOAST_MS 1000

#define COLOR_HIGH GColorGreen
#define COLOR_LOW GColorChromeYellow
#define COLOR_DIM GColorLightGray
#define COLOR_NIGHT GColorOxfordBlue

typedef enum { VIEW_DAY, VIEW_SPAN } ViewMode;

static Window *s_window;
static Layer *s_layer;
static ViewMode s_mode;
static int s_offset;              // selected day − today (one-day view)
static int32_t s_cursor = INT32_MIN;
static bool s_dragging;
static AppTimer *s_hold_timer;
static AppTimer *s_toast_timer;
static char s_toast[16];
static bool s_request_failed;
static int32_t s_last_today;

// touch
static bool s_touch_down;
static int16_t s_touch_x0;
static int16_t s_touch_y0;
static bool s_touch_ignored;

static const char *const SIZE_NAMES[3] = { "Text: M", "Text: L", "Text: XL" };

// ---- state helpers --------------------------------------------------------------------------

static int32_t prv_selected_day(void) {
  return today_jst_day() + s_offset;
}

static bool prv_is_home(void) {
  return s_mode == VIEW_DAY && s_offset == 0;
}

static void prv_spec(GraphSpec *spec) {
  const Config *cfg = store_config();
  int32_t now = now_jst_min();
  if (s_mode == VIEW_SPAN) {
    spec->start = now - cfg->span_past * 60;
    spec->end = now + cfg->span_future * 60;
    spec->day_ticks = false;
  } else {
    spec->start = prv_selected_day() * MIN_PER_DAY;
    spec->end = spec->start + MIN_PER_DAY;
    spec->day_ticks = true;
  }
  spec->now = (s_mode == VIEW_SPAN || s_offset == 0) ? now : INT32_MIN;
  spec->cursor = s_cursor;
}

static void prv_clear_cursor(void) {
  s_cursor = INT32_MIN;
  s_dragging = false;
  if (s_hold_timer) {
    app_timer_cancel(s_hold_timer);
    s_hold_timer = NULL;
  }
}

static void prv_hold_timeout(void *data) {
  s_hold_timer = NULL;
  s_cursor = INT32_MIN;
  layer_mark_dirty(s_layer);
}

static void prv_start_hold_timer(void) {
  if (s_hold_timer) app_timer_cancel(s_hold_timer);
  s_hold_timer = app_timer_register(store_config()->drag_return_s * 1000, prv_hold_timeout, NULL);
}

// Ask the phone for the selected day when the watch doesn't have it.
static void prv_ensure_day(void) {
  if (s_mode != VIEW_DAY) return;
  int32_t day = prv_selected_day();
  if (store_has_day(day)) return;
  if (!store_station()->valid) return;
  s_request_failed = false;
  if (!comm_phone_connected()) {
    s_request_failed = true;
    return;
  }
  comm_request_day(day);
}

static void prv_set_offset(int offset) {
  if (offset < -REMOTE_DAYS) offset = -REMOTE_DAYS;
  if (offset > REMOTE_DAYS) offset = REMOTE_DAYS;
  s_offset = offset;
  s_mode = VIEW_DAY;
  s_request_failed = false;
  prv_ensure_day();
  layer_mark_dirty(s_layer);
}

static void prv_go_home(void) {
  s_mode = VIEW_DAY;
  prv_set_offset(0);
}

// Returns true when the press only cleared a drag reading (spec: no other action then).
static bool prv_consume_cursor(void) {
  if (s_cursor == INT32_MIN) return false;
  prv_clear_cursor();
  layer_mark_dirty(s_layer);
  return true;
}

// ---- drawing --------------------------------------------------------------------------------

static void prv_format_height(char *buf, size_t size, int cm) {
  int a = cm < 0 ? -cm : cm;
  snprintf(buf, size, "%s%d.%02dm", cm < 0 ? "-" : "", a / 100, a % 100);
}

// Rising (+1), falling (−1) or slack (0) at jst minute t.
static int prv_trend(int32_t t) {
  int slack = store_config()->slack_min;
  TideEvent ev;
  int32_t et;
  if (store_event_before(t + 1, &ev, &et) && t - et <= slack) return 0;
  int32_t ets[1];
  if (store_events_after(t, &ev, ets, 1) == 1 && ets[0] - t <= slack) return 0;
  int16_t a, b;
  if (!store_height_at(t - 5, &a) || !store_height_at(t + 5, &b)) return 0;
  return b >= a ? 1 : -1;
}

static void prv_draw_header(GContext *ctx, const DayData *day, bool has_day) {
  GFont hf = font_get(FR_HEADER);
  int32_t now = now_jst_min();
  char buf[48];
  char name[8] = "";
  // Left top
  if (s_mode == VIEW_SPAN) {
    DayData today;
    if (store_get_day(now / MIN_PER_DAY, &today) && today.name < 5) strncpy(name, TIDE_NAMES[today.name], sizeof(name) - 1);
    const Config *cfg = store_config();
    snprintf(buf, sizeof(buf), "−%dh〜+%dh %s", cfg->span_past, cfg->span_future, name);
  } else {
    int32_t d = prv_selected_day();
    int month, mday;
    day_month_mday(d, &month, &mday);
    if (has_day && day->name < 5) strncpy(name, TIDE_NAMES[day->name], sizeof(name) - 1);
    snprintf(buf, sizeof(buf), "%d/%d(%s) %s", month, mday, WEEKDAYS[day_of_week(d)], name);
  }
  draw_text(ctx, buf, hf, GColorWhite, 4, -2);

  // Left bottom
  int y2 = 19;
  if (s_cursor != INT32_MIN) {
    char hm[8];
    format_hm(hm, sizeof(hm), (int)(s_cursor % MIN_PER_DAY), true);
    int16_t h;
    char hs[12] = "--";
    if (store_height_at(s_cursor, &h)) prv_format_height(hs, sizeof(hs), h);
    snprintf(buf, sizeof(buf), "▶ %s %s", hm, hs);
    draw_text(ctx, buf, hf, GColorWhite, 4, y2);
  } else if (s_mode == VIEW_SPAN || s_offset == 0) {
    int16_t h;
    if (store_height_at(now, &h)) {
      char hs[12];
      prv_format_height(hs, sizeof(hs), h);
      snprintf(buf, sizeof(buf), "今 %s ", hs);
      int x = 4 + draw_text(ctx, buf, hf, GColorWhite, 4, y2);
      int trend = prv_trend(now);
      if (trend > 0) draw_text(ctx, "↑上げ", hf, COLOR_HIGH, x + 3, y2);
      else if (trend < 0) draw_text(ctx, "↓下げ", hf, COLOR_LOW, x + 3, y2);
      else draw_text(ctx, "潮止まり", hf, GColorWhite, x + 3, y2);
    }
  } else if (has_day) {
    int hi = INT16_MIN, lo = INT16_MAX;
    for (int k = 0; k < day->n_events; k++) {
      if (day->ev[k].high && day->ev[k].h > hi) hi = day->ev[k].h;
      if (!day->ev[k].high && day->ev[k].h < lo) lo = day->ev[k].h;
    }
    char range[16] = "--";
    if (hi != INT16_MIN && lo != INT16_MAX) prv_format_height(range, sizeof(range), hi - lo);
    snprintf(buf, sizeof(buf), "%+d日 干満差%s", s_offset, range);
    // Keep clear of the clock: drop the space when the line is too long (e.g. +30日).
    if (text_width(buf, hf) > CLOCK_LEFT - 8) snprintf(buf, sizeof(buf), "%+d日干満差%s", s_offset, range);
    draw_text(ctx, buf, hf, COLOR_DIM, 4, y2);
  } else {
    snprintf(buf, sizeof(buf), "%+d日", s_offset);
    draw_text(ctx, buf, hf, COLOR_DIM, 4, y2);
  }

  // Right: the current time
  char clock[8];
  format_hm(clock, sizeof(clock), (int)(now % MIN_PER_DAY), true);
  // Same size on every day (v0.1.1; v0.1.0 shrank it on other days).
  GFont cf = font_get(FR_CLOCK);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, clock, cf, GRect(100, 4, SCREEN_W - 103, 44),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
}

static void prv_draw_message(GContext *ctx, const char *text, GColor color) {
  GFont f = font_get(FR_MESSAGE);
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, f, GRect(8, GRAPH_TOP + 40, SCREEN_W - 16, 80),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

static void prv_draw_sun(GContext *ctx, const DayData *day) {
  GFont f = font_get(FR_SUN);
  char t[8], buf[20];
  int x = 6;
  int sq = 8;
  int y = SUN_Y + 2;
  GSize ts = graphics_text_layout_get_content_size("日", f, GRect(0, 0, 50, 50), GTextOverflowModeFill, GTextAlignmentLeft);
  int box_y = y + (ts.h - sq) / 2 + 2;
  graphics_context_set_fill_color(ctx, GColorYellow);
  graphics_fill_rect(ctx, GRect(x, box_y, sq, sq), 1, GCornersAll);
  format_hm(t, sizeof(t), day->sunrise, true);
  snprintf(buf, sizeof(buf), "日出 %s", t);
  draw_text(ctx, buf, f, GColorWhite, x + sq + 4, y);
  x = 104;
  graphics_context_set_fill_color(ctx, COLOR_NIGHT);
  graphics_fill_rect(ctx, GRect(x, box_y, sq, sq), 1, GCornersAll);
  graphics_context_set_stroke_color(ctx, COLOR_DIM);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_rect(ctx, GRect(x, box_y, sq, sq));
  format_hm(t, sizeof(t), day->sunset, true);
  snprintf(buf, sizeof(buf), "日入 %s", t);
  draw_text(ctx, buf, f, GColorWhite, x + sq + 4, y);
}

static void prv_draw_station(GContext *ctx) {
  const StationInfo *st = store_station();
  char buf[48];
  GColor color = COLOR_DIM;
  int32_t today = today_jst_day();
  if (st->valid && !store_has_day(today + 1) && store_has_day(today)) {
    snprintf(buf, sizeof(buf), "Open app on phone");
    color = GColorChromeYellow;
  } else if (!st->valid) {
    return;
  } else if (st->dist_km != 0xFFFF) {
    snprintf(buf, sizeof(buf), "%s %dkm", st->name, st->dist_km);
  } else {
    snprintf(buf, sizeof(buf), "%s", st->name);
  }
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, buf, font_get(FR_STATION), GRect(0, STATION_Y, SCREEN_W, 18),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

static const char *prv_no_data_message(void) {
  const StationInfo *st = store_station();
  int status = comm_status();
  if (status == STATUS_NO_STATION) return "Choose a station in the phone app settings";
  if (!st->valid) {
    if (status == STATUS_CALCULATING || status == STATUS_UPDATING) return "Calculating tides…";
    return comm_phone_connected() ? "Connecting to phone…" : "Phone not connected";
  }
  int32_t today = today_jst_day();
  if (s_mode == VIEW_DAY && s_offset != 0) {
    if (s_request_failed) return "Phone not connected";
    return "Loading…";
  }
  if (!store_has_day(today)) {
    if (status == STATUS_CALCULATING || status == STATUS_UPDATING) return "Calculating tides…";
    if (comm_phone_connected() && !comm_ever_received()) return "Connecting to phone…";
    return "No data. Open the app on your phone";
  }
  return NULL;
}

static void prv_update_proc(Layer *layer, GContext *ctx) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);

  int32_t shown_day = s_mode == VIEW_SPAN ? today_jst_day() : prv_selected_day();
  DayData day;
  bool has_day = store_get_day(shown_day, &day);
  prv_draw_header(ctx, &day, has_day);

  const StationInfo *st = store_station();
  if (has_day && st->valid) {
    GraphSpec spec;
    prv_spec(&spec);
    graph_draw(ctx, GRect(0, GRAPH_TOP, SCREEN_W, GRAPH_FRAME_H), &spec);
    prv_draw_sun(ctx, &day);
  } else {
    const char *msg = prv_no_data_message();
    if (msg) prv_draw_message(ctx, msg, GColorWhite);
  }
  if (comm_status() == STATUS_UPDATING && has_day) {
    GFont f = font_get(FR_STATION);
    graphics_context_set_text_color(ctx, GColorChromeYellow);
    graphics_draw_text(ctx, "Updating…", f, GRect(0, STATION_Y, SCREEN_W, 18), GTextOverflowModeFill,
                       GTextAlignmentCenter, NULL);
  } else {
    prv_draw_station(ctx);
  }

  if (s_toast[0]) {
    GFont f = font_get(FR_MESSAGE);
    GRect box = GRect(50, 96, 100, 34);
    graphics_context_set_fill_color(ctx, GColorDarkGray);
    graphics_fill_rect(ctx, box, 6, GCornersAll);
    graphics_context_set_text_color(ctx, GColorWhite);
    graphics_draw_text(ctx, s_toast, f, GRect(box.origin.x, box.origin.y + 5, box.size.w, 26),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
}

// ---- buttons --------------------------------------------------------------------------------

static void prv_up(ClickRecognizerRef r, void *ctx) {
  if (prv_consume_cursor()) return;
  prv_set_offset(s_mode == VIEW_SPAN ? -1 : s_offset - 1);
}

static void prv_down(ClickRecognizerRef r, void *ctx) {
  if (prv_consume_cursor()) return;
  prv_set_offset(s_mode == VIEW_SPAN ? 1 : s_offset + 1);
}

static void prv_select(ClickRecognizerRef r, void *ctx) {
  if (prv_consume_cursor()) return;
  if (prv_is_home()) {
    s_mode = VIEW_SPAN;
    layer_mark_dirty(s_layer);
  } else {
    prv_go_home();
  }
}

static void prv_select_long(ClickRecognizerRef r, void *ctx) {
  prv_clear_cursor();
  layer_mark_dirty(s_layer);
  now_window_push();
}

static void prv_toast_done(void *data) {
  s_toast_timer = NULL;
  s_toast[0] = '\0';
  layer_mark_dirty(s_layer);
}

static void prv_down_long(ClickRecognizerRef r, void *ctx) {
  int size = (store_text_size() + 1) % 3;
  store_set_text_size(size);
  fonts_set_size_step(size);
  strncpy(s_toast, SIZE_NAMES[size], sizeof(s_toast) - 1);
  if (s_toast_timer) app_timer_cancel(s_toast_timer);
  s_toast_timer = app_timer_register(TOAST_MS, prv_toast_done, NULL);
  layer_mark_dirty(s_layer);
}

static void prv_back(ClickRecognizerRef r, void *ctx) {
  if (prv_consume_cursor()) return;
  if (!prv_is_home()) {
    prv_go_home();
    return;
  }
  window_stack_pop(true);
}

static void prv_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, prv_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select);
  window_single_click_subscribe(BUTTON_ID_BACK, prv_back);
  window_long_click_subscribe(BUTTON_ID_SELECT, 500, prv_select_long, NULL);
  window_long_click_subscribe(BUTTON_ID_DOWN, 500, prv_down_long, NULL);
}

// ---- touch ----------------------------------------------------------------------------------

static bool prv_in_graph(int y) {
  return y >= GRAPH_TOP && y < GRAPH_TOP + GRAPH_FRAME_H;
}

static void prv_touch(const TouchEvent *e, void *context) {
  if (!s_window || window_stack_get_top_window() != s_window) return;
  switch (e->type) {
    case TouchEvent_Touchdown:
      s_touch_down = true;
      s_touch_ignored = e->non_navigational;
      s_touch_x0 = e->x;
      s_touch_y0 = e->y;
      s_dragging = false;
      break;
    case TouchEvent_PositionUpdate:
      if (!s_touch_down || s_touch_ignored) break;
      if (!s_dragging) {
        int dx = e->x - s_touch_x0;
        int dy = e->y - s_touch_y0;
        if (dx * dx + dy * dy >= DRAG_START_PX * DRAG_START_PX && prv_in_graph(s_touch_y0)) {
          s_dragging = true;
          if (s_hold_timer) {
            app_timer_cancel(s_hold_timer);
            s_hold_timer = NULL;
          }
        }
      }
      if (s_dragging) {
        GraphSpec spec;
        prv_spec(&spec);
        s_cursor = graph_x_to_min(GRect(0, GRAPH_TOP, SCREEN_W, GRAPH_FRAME_H), &spec, e->x);
        layer_mark_dirty(s_layer);
      }
      break;
    case TouchEvent_Liftoff:
      if (!s_touch_down || s_touch_ignored) {
        s_touch_down = false;
        break;
      }
      s_touch_down = false;
      if (s_dragging) {
        s_dragging = false;
        prv_start_hold_timer();
        break;
      }
      // A tap.
      if (prv_consume_cursor()) break;
      if (s_touch_x0 < EDGE_W) prv_set_offset(s_mode == VIEW_SPAN ? -1 : s_offset - 1);
      else if (s_touch_x0 >= SCREEN_W - EDGE_W) prv_set_offset(s_mode == VIEW_SPAN ? 1 : s_offset + 1);
      break;
  }
}

// ---- lifecycle ------------------------------------------------------------------------------

void day_window_on_tick(void) {
  if (!s_layer) return;
  int32_t today = today_jst_day();
  if (today != s_last_today) {
    // Midnight: keep showing the same calendar day as an offset from the new today.
    s_offset -= (int)(today - s_last_today);
    s_last_today = today;
    if (s_offset < -REMOTE_DAYS || s_offset > REMOTE_DAYS) s_offset = 0;
  }
  layer_mark_dirty(s_layer);
}

void day_window_on_comm(int event) {
  if (!s_layer) return;
  if (event == COMM_EVENT_REQUEST_FAILED) s_request_failed = true;
  if (event == COMM_EVENT_STATION) prv_ensure_day();
  layer_mark_dirty(s_layer);
}

static void prv_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, prv_update_proc);
  layer_add_child(root, s_layer);
  s_last_today = today_jst_day();
  s_mode = store_config()->start_view == 1 ? VIEW_SPAN : VIEW_DAY;
  s_offset = 0;
  touch_service_subscribe(prv_touch, NULL);
}

static void prv_unload(Window *window) {
  touch_service_unsubscribe();
  prv_clear_cursor();
  layer_destroy(s_layer);
  s_layer = NULL;
}

void day_window_go_home(void) {
  if (!s_layer) return;
  prv_clear_cursor();
  prv_go_home();
}

void day_window_push(void) {
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, prv_click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = prv_load,
    .unload = prv_unload,
  });
  window_stack_push(s_window, false);
}
