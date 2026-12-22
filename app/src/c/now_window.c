// "Now" detail screen (B): current level, trend and rate, next two high/low waters, optional tide
// bar and offshore wave/temperature (spec: 今の詳細画面). Always about today; opened on top of the
// main screen, so the back button returns to it.
#include "app.h"

#define SCREEN_W 200
#define BAR_W 16

#define COLOR_HIGH GColorGreen
#define COLOR_LOW GColorChromeYellow
#define COLOR_DIM GColorLightGray

static Window *s_window;
static Layer *s_layer;

static void prv_format_height(char *buf, size_t size, int cm) {
  int a = cm < 0 ? -cm : cm;
  snprintf(buf, size, "%s%d.%02dm", cm < 0 ? "-" : "", a / 100, a % 100);
}

static void prv_draw_bar(GContext *ctx, GRect r, int32_t now, int16_t h) {
  TideEvent prev, next;
  int32_t pt, nts[1];
  if (!store_event_before(now + 1, &prev, &pt) || store_events_after(now, &next, nts, 1) != 1) return;
  int lo = prev.h < next.h ? prev.h : next.h;
  int hi = prev.h < next.h ? next.h : prev.h;
  if (hi <= lo) return;
  int frac = (h - lo) * 1000 / (hi - lo);
  if (frac < 0) frac = 0;
  if (frac > 1000) frac = 1000;
  int water = r.size.h * frac / 1000;  // water fills from the top; more water = higher tide
  int edge = r.origin.y + water;
  // water: wave marks
  graphics_context_set_stroke_color(ctx, GColorPictonBlue);
  graphics_context_set_stroke_width(ctx, 1);
  for (int y = r.origin.y + 2; y < edge - 2; y += 7) {
    for (int x = r.origin.x + 1; x < r.origin.x + r.size.w - 3; x += 6) {
      graphics_draw_line(ctx, GPoint(x, y + 1), GPoint(x + 2, y - 1));
      graphics_draw_line(ctx, GPoint(x + 2, y - 1), GPoint(x + 4, y + 1));
    }
  }
  // sand: dots
  graphics_context_set_fill_color(ctx, GColorChromeYellow);
  int row = 0;
  for (int y = edge + 5; y < r.origin.y + r.size.h; y += 7, row++) {
    for (int x = r.origin.x + 3 + (row % 2) * 3; x < r.origin.x + r.size.w - 1; x += 6) {
      graphics_fill_rect(ctx, GRect(x, y, 2, 2), 0, GCornerNone);
    }
  }
  // arrow at the water line: rising water moves down the bar
  bool rising = next.high;
  GColor color = rising ? COLOR_HIGH : COLOR_LOW;
  int cx = r.origin.x + r.size.w / 2;
  GPathInfo info = { .num_points = 3, .points = (GPoint[3]) {
    GPoint(cx - 6, rising ? edge - 5 : edge + 5), GPoint(cx + 6, rising ? edge - 5 : edge + 5),
    GPoint(cx, rising ? edge + 5 : edge - 5) } };
  GPath *path = gpath_create(&info);
  graphics_context_set_fill_color(ctx, color);
  gpath_draw_filled(ctx, path);
  gpath_destroy(path);
}

static void prv_update_proc(Layer *layer, GContext *ctx) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  const Config *cfg = store_config();
  const StationInfo *st = store_station();
  int32_t now = now_jst_min();
  int32_t today = now / MIN_PER_DAY;
  char buf[48];

  // Header
  DayData day;
  bool has_day = store_get_day(today, &day);
  int month, mday;
  day_month_mday(today, &month, &mday);
  snprintf(buf, sizeof(buf), "%d/%d(%s) %s", month, mday, WEEKDAYS[day_of_week(today)],
           has_day && day.name < 5 ? TIDE_NAMES[day.name] : "");
  draw_text(ctx, buf, font_get(FR_HEADER), GColorWhite, 4, -2);
  char clock[8];
  format_hm(clock, sizeof(clock), (int)(now % MIN_PER_DAY), true);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, clock, font_get(FR_CLOCK), GRect(100, 0, SCREEN_W - 103, 40),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);

  int16_t h;
  if (!has_day || !store_height_at(now, &h)) {
    graphics_context_set_text_color(ctx, GColorWhite);
    graphics_draw_text(ctx, "No data. Open the app on your phone", font_get(FR_MESSAGE), GRect(8, 90, SCREEN_W - 16, 80),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    return;
  }

  int x0 = 6;
  if (cfg->show_bar) {
    prv_draw_bar(ctx, GRect(4, 44, BAR_W, 150), now, h);
    x0 = 4 + BAR_W + 8;
  }

  // Now
  draw_text(ctx, "今", font_get(FR_NOW_SUB), COLOR_DIM, x0, 40);
  prv_format_height(buf, sizeof(buf), h);
  draw_text(ctx, buf, font_get(FR_NOW_LEVEL), GColorWhite, x0 - 2, 54);
  int16_t a, b;
  if (store_height_at(now - 30, &a) && store_height_at(now + 30, &b)) {
    int rate = b - a;
    bool slack = false;
    TideEvent ev;
    int32_t et, ets[1];
    if (store_event_before(now + 1, &ev, &et) && now - et <= cfg->slack_min) slack = true;
    if (store_events_after(now, &ev, ets, 1) == 1 && ets[0] - now <= cfg->slack_min) slack = true;
    const char *label = slack ? "潮止まり" : rate >= 0 ? "↑上げ" : "↓下げ";
    GColor color = slack ? GColorWhite : rate >= 0 ? COLOR_HIGH : COLOR_LOW;
    snprintf(buf, sizeof(buf), "%s %+dcm/h", label, rate);
    draw_text(ctx, buf, font_get(FR_NOW_SUB), color, x0, 100);
  }
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(x0, 123), GPoint(SCREEN_W - 6, 123));

  // Next two high/low waters
  TideEvent next[2];
  int32_t next_t[2];
  int n = store_events_after(now, next, next_t, 2);
  GFont ef = font_get(FR_NOW_EVENT);
  GFont sf = font_get(FR_NOW_SMALL);
  int row_h = 36;
  for (int i = 0; i < n; i++) {
    int y = 125 + i * row_h;
    char hm[8];
    format_hm(hm, sizeof(hm), (int)(next_t[i] % MIN_PER_DAY), true);
    snprintf(buf, sizeof(buf), "%s %s", next[i].high ? "満" : "干", hm);
    draw_text(ctx, buf, ef, next[i].high ? COLOR_HIGH : COLOR_LOW, x0, y - 2);
    char hs[12];
    prv_format_height(hs, sizeof(hs), next[i].h);
    graphics_context_set_text_color(ctx, GColorWhite);
    graphics_draw_text(ctx, hs, font_get(FR_NOW_SUB), GRect(110, y, SCREEN_W - 116, 20),
                       GTextOverflowModeFill, GTextAlignmentRight, NULL);
    int left = (int)(next_t[i] - now);
    snprintf(buf, sizeof(buf), "あと %d:%02d", left / 60, left % 60);
    draw_text(ctx, buf, sf, COLOR_DIM, x0 + 6, y + row_h / 2);
  }

  // Offshore wave height / water temperature
  if (cfg->show_wave || cfg->show_temp) {
    const Marine *m = store_marine();
    char wave[12] = "--", temp[12] = "--", when[12] = "";
    if (m->valid && m->wave_cm != NO_VALUE) snprintf(wave, sizeof(wave), "%d.%dm", m->wave_cm / 100, (m->wave_cm % 100) / 10);
    if (m->valid && m->temp_10 != NO_VALUE) snprintf(temp, sizeof(temp), "%d°", (m->temp_10 + (m->temp_10 >= 0 ? 5 : -5)) / 10);
    if (m->valid && m->fetched) {
      char hm[8];
      format_hm(hm, sizeof(hm), (int)(((m->fetched + 9 * 3600) / 60) % MIN_PER_DAY), true);
      snprintf(when, sizeof(when), " (%s)", hm);
    }
    snprintf(buf, sizeof(buf), "沖%s%s%s%s%s", cfg->show_wave ? " 波" : "", cfg->show_wave ? wave : "",
             cfg->show_temp ? " 水温" : "", cfg->show_temp ? temp : "", when);
    draw_text(ctx, buf, font_get(FR_SUN), COLOR_DIM, x0, 196);
  }

  if (st->valid) {
    graphics_context_set_text_color(ctx, COLOR_DIM);
    graphics_draw_text(ctx, st->name, font_get(FR_STATION), GRect(0, 211, SCREEN_W, 18),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
}

static void prv_select(ClickRecognizerRef r, void *ctx) {
  // Center: back to today's one-day view (spec: どの画面からでも中央ボタンで今日に戻る).
  window_stack_pop(true);
  day_window_go_home();
}

static void prv_noop(ClickRecognizerRef r, void *ctx) {
}

static void prv_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select);
  window_single_click_subscribe(BUTTON_ID_UP, prv_noop);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_noop);
}

void now_window_on_comm(int event) {
  if (s_layer) layer_mark_dirty(s_layer);
}

void now_window_on_tick(void) {
  if (s_layer) layer_mark_dirty(s_layer);
}

bool now_window_visible(void) {
  return s_window && window_stack_get_top_window() == s_window;
}

static void prv_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, prv_update_proc);
  layer_add_child(root, s_layer);
}

static void prv_unload(Window *window) {
  layer_destroy(s_layer);
  s_layer = NULL;
  window_destroy(s_window);
  s_window = NULL;
}

void now_window_push(void) {
  if (s_window) return;
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, prv_click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = prv_load,
    .unload = prv_unload,
  });
  window_stack_push(s_window, true);
}
