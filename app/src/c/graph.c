// Tide graph (spec: 潮位グラフの描き方) and small text drawing helpers.
#include "app.h"

#define MAX_LABELS 16

#define COLOR_CURVE GColorPictonBlue
#define COLOR_HIGH GColorGreen
#define COLOR_LOW GColorChromeYellow
#define COLOR_NOW GColorYellow
#define COLOR_NIGHT GColorOxfordBlue
#define COLOR_GRID GColorDarkGray
#define COLOR_DIM GColorLightGray

// ---- text helpers ---------------------------------------------------------------------------

int text_width(const char *text, GFont font) {
  GSize s = graphics_text_layout_get_content_size(text, font, GRect(0, 0, 400, 100),
                                                  GTextOverflowModeFill, GTextAlignmentLeft);
  return s.w;
}

int draw_text(GContext *ctx, const char *text, GFont font, GColor color, int x, int y) {
  int w = text_width(text, font);
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, GRect(x, y, w + 4, 60), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  return w;
}

void draw_text_outlined(GContext *ctx, const char *text, GFont font, GColor color, GColor outline, GRect box) {
  graphics_context_set_text_color(ctx, outline);
  static const int8_t OFF[8][2] = { {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1} };
  for (int i = 0; i < 8; i++) {
    GRect b = box;
    b.origin.x += OFF[i][0];
    b.origin.y += OFF[i][1];
    graphics_draw_text(ctx, text, font, b, GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

// ---- geometry -------------------------------------------------------------------------------

// Axis label column and tick label row grow with the text size step.
static int prv_axis_w(void) {
  int w = text_width("-0.5", font_get(FR_TICK)) + 4;
  return w < 26 ? 26 : w;
}

static int prv_tick_h(void) {
  return font_px(FR_TICK);
}

GRect graph_plot_rect(GRect frame) {
  int aw = prv_axis_w();
  return GRect(frame.origin.x + aw, frame.origin.y, frame.size.w - aw, frame.size.h - prv_tick_h());
}

static int prv_x(GRect plot, const GraphSpec *s, int32_t t) {
  return plot.origin.x + (int)((int64_t)(t - s->start) * (plot.size.w - 1) / (s->end - s->start));
}

int32_t graph_x_to_min(GRect frame, const GraphSpec *s, int x) {
  GRect plot = graph_plot_rect(frame);
  if (x < plot.origin.x) x = plot.origin.x;
  if (x > plot.origin.x + plot.size.w - 1) x = plot.origin.x + plot.size.w - 1;
  return s->start + (int32_t)((int64_t)(x - plot.origin.x) * (s->end - s->start) / (plot.size.w - 1));
}

static int prv_y(GRect plot, const StationInfo *st, int h) {
  int range = st->axis_hi - st->axis_lo;
  return plot.origin.y + plot.size.h - 1 - (h - st->axis_lo) * (plot.size.h - 1) / range;
}

// ---- parts ----------------------------------------------------------------------------------

static void prv_fill_span(GContext *ctx, GRect plot, const GraphSpec *s, int32_t a, int32_t b) {
  if (b <= s->start || a >= s->end) return;
  if (a < s->start) a = s->start;
  if (b > s->end) b = s->end;
  int xa = prv_x(plot, s, a);
  int xb = prv_x(plot, s, b);
  graphics_fill_rect(ctx, GRect(xa, plot.origin.y, xb - xa + 1, plot.size.h), 0, GCornerNone);
}

static void prv_draw_night(GContext *ctx, GRect plot, const GraphSpec *s) {
  graphics_context_set_fill_color(ctx, COLOR_NIGHT);
  int32_t first = s->start / MIN_PER_DAY - 1;
  int32_t last = (s->end - 1) / MIN_PER_DAY;
  for (int32_t d = first; d <= last; d++) {
    DayData a, b;
    bool has_a = store_get_day(d, &a);
    bool has_b = store_get_day(d + 1, &b);
    if (!has_a && !has_b) continue;
    int sunset = has_a ? a.sunset : b.sunset;
    int sunrise = has_b ? b.sunrise : a.sunrise;
    prv_fill_span(ctx, plot, s, d * MIN_PER_DAY + sunset, (d + 1) * MIN_PER_DAY + sunrise);
  }
}

static void prv_draw_grid(GContext *ctx, GRect frame, GRect plot, const StationInfo *st) {
  int range = st->axis_hi - st->axis_lo;
  int step = range <= 300 ? 50 : 100;
  GFont font = font_get(FR_TICK);
  GSize ls = graphics_text_layout_get_content_size("0.0", font, GRect(0, 0, 40, 40),
                                                   GTextOverflowModeFill, GTextAlignmentLeft);
  for (int h = st->axis_lo; h <= st->axis_hi; h += step) {
    int y = prv_y(plot, st, h);
    graphics_context_set_stroke_color(ctx, COLOR_GRID);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_draw_line(ctx, GPoint(plot.origin.x, y), GPoint(plot.origin.x + plot.size.w - 1, y));
    char buf[16];
    int a = h < 0 ? -h : h;
    snprintf(buf, sizeof(buf), "%s%d.%d", h < 0 ? "-" : "", a / 100, (a % 100) / 10);
    graphics_context_set_text_color(ctx, COLOR_DIM);
    int ty = y - ls.h / 2 - 2;
    if (h == st->axis_lo) ty = y - ls.h - 1;  // keep clear of the tick labels below
    if (ty < frame.origin.y - 2) ty = frame.origin.y - 2;
    graphics_draw_text(ctx, buf, font, GRect(frame.origin.x, ty, plot.origin.x - frame.origin.x - 3, ls.h + 4),
                       GTextOverflowModeFill, GTextAlignmentRight, NULL);
  }
}

static void prv_draw_ticks(GContext *ctx, GRect frame, GRect plot, const GraphSpec *s) {
  GFont font = font_get(FR_TICK);
  int32_t span = s->end - s->start;
  int32_t step = s->day_ticks || span <= 24 * 60 ? 360 : 720;
  int32_t t = ((s->start + step - 1) / step) * step;
  int y = plot.origin.y + plot.size.h;
  for (; t <= s->end; t += step) {
    int x = prv_x(plot, s, t);
    char buf[4];
    int hour = (int)((t % MIN_PER_DAY) / 60);
    if (s->day_ticks && t == s->end) hour = 24;
    snprintf(buf, sizeof(buf), "%d", hour);
    int w = text_width(buf, font);
    int lx = x - w / 2;
    if (lx + w > frame.origin.x + frame.size.w) lx = frame.origin.x + frame.size.w - w;
    graphics_context_set_stroke_color(ctx, COLOR_GRID);
    graphics_draw_line(ctx, GPoint(x, y - 3), GPoint(x, y - 1));
    graphics_context_set_text_color(ctx, COLOR_DIM);
    graphics_draw_text(ctx, buf, font, GRect(lx, y - 3, w + 4, 20), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
}

static void prv_draw_curve(GContext *ctx, GRect plot, const GraphSpec *s, const StationInfo *st) {
  graphics_context_set_stroke_color(ctx, COLOR_CURVE);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_context_set_antialiased(ctx, true);
  bool have_prev = false;
  GPoint prev = GPoint(0, 0);
  for (int x = plot.origin.x; x < plot.origin.x + plot.size.w; x += 2) {
    int32_t t = s->start + (int32_t)((int64_t)(x - plot.origin.x) * (s->end - s->start) / (plot.size.w - 1));
    int16_t h;
    if (!store_height_at(t, &h)) {
      have_prev = false;
      continue;
    }
    GPoint p = GPoint(x, prv_y(plot, st, h));
    if (have_prev) graphics_draw_line(ctx, prev, p);
    prev = p;
    have_prev = true;
  }
  // close the last pixel column
  int16_t h;
  if (have_prev && store_height_at(s->end, &h)) {
    graphics_draw_line(ctx, prev, GPoint(plot.origin.x + plot.size.w - 1, prv_y(plot, st, h)));
  }
}

static bool prv_overlaps(GRect a, GRect b) {
  return a.origin.x < b.origin.x + b.size.w && b.origin.x < a.origin.x + a.size.w &&
         a.origin.y < b.origin.y + b.size.h && b.origin.y < a.origin.y + a.size.h;
}

static bool prv_fits(GRect r, GRect plot, const GRect *placed, int n) {
  if (r.origin.x < plot.origin.x || r.origin.x + r.size.w > plot.origin.x + plot.size.w) return false;
  if (r.origin.y < plot.origin.y - 2 || r.origin.y + r.size.h > plot.origin.y + plot.size.h + 2) return false;
  for (int i = 0; i < n; i++) {
    if (prv_overlaps(r, placed[i])) return false;
  }
  return true;
}

static int prv_clamp_x(int x, int w, GRect plot) {
  if (x < plot.origin.x) x = plot.origin.x;
  if (x + w > plot.origin.x + plot.size.w) x = plot.origin.x + plot.size.w - w;
  return x;
}

static void prv_draw_events(GContext *ctx, GRect plot, const GraphSpec *s, const StationInfo *st) {
  GFont font = font_get(FR_EVENT);
  GRect placed[MAX_LABELS];
  int n_placed = 0;
  int32_t first = s->start / MIN_PER_DAY;
  int32_t last = s->end / MIN_PER_DAY;
  for (int32_t d = first; d <= last; d++) {
    DayData day;
    if (!store_get_day(d, &day)) continue;
    for (int k = 0; k < day.n_events; k++) {
      const TideEvent *e = &day.ev[k];
      int32_t t = d * MIN_PER_DAY + e->minute;
      if (t < s->start || t > s->end) continue;
      int x = prv_x(plot, s, t);
      int y = prv_y(plot, st, e->h);
      GColor color = e->high ? COLOR_HIGH : COLOR_LOW;
      graphics_context_set_fill_color(ctx, color);
      graphics_fill_circle(ctx, GPoint(x, y), 3);

      char buf[8];
      format_hm(buf, sizeof(buf), e->minute, true);
      GSize ts = graphics_text_layout_get_content_size(buf, font, GRect(0, 0, 100, 60),
                                                       GTextOverflowModeFill, GTextAlignmentLeft);
      int w = ts.w + 2;
      int h = ts.h + 2;
      int above = y - 5 - h;
      int below = y + 3;
      int cx = prv_clamp_x(x - w / 2, w, plot);
      int first_y = e->high ? above : below;
      int other_y = e->high ? below : above;
      GRect tries[8] = {
        GRect(cx, first_y, w, h),
        GRect(cx, other_y, w, h),
        GRect(prv_clamp_x(x + 4, w, plot), first_y, w, h),
        GRect(prv_clamp_x(x - w - 4, w, plot), first_y, w, h),
        GRect(cx, e->high ? first_y - h : first_y + h, w, h),
        GRect(prv_clamp_x(x + 4, w, plot), other_y, w, h),
        GRect(prv_clamp_x(x - w - 4, w, plot), other_y, w, h),
        GRect(cx, e->high ? other_y + h : other_y - h, w, h),
      };
      GRect box = tries[0];
      bool found = false;
      for (int i = 0; i < 8 && !found; i++) {
        if (prv_fits(tries[i], plot, placed, n_placed)) {
          box = tries[i];
          found = true;
        }
      }
      if (!found) {
        // Keep it on screen even if it touches another label.
        box = tries[0];
        if (box.origin.y < plot.origin.y) box = tries[1];
      }
      if (n_placed < MAX_LABELS) placed[n_placed++] = box;
      draw_text_outlined(ctx, buf, font, color, GColorBlack, GRect(box.origin.x + 1, box.origin.y - 1, w + 4, h + 4));
    }
  }
}

static void prv_draw_marker(GContext *ctx, GRect plot, const GraphSpec *s, const StationInfo *st,
                            int32_t t, GColor color, bool ring) {
  if (t == INT32_MIN || t < s->start || t > s->end) return;
  int x = prv_x(plot, s, t);
  int16_t h;
  bool has = store_height_at(t, &h);
  if (!ring) {
    graphics_context_set_stroke_color(ctx, color);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_draw_line(ctx, GPoint(x, plot.origin.y), GPoint(x, plot.origin.y + plot.size.h - 1));
  }
  if (!has) return;
  GPoint p = GPoint(x, prv_y(plot, st, h));
  if (ring) {
    graphics_context_set_stroke_color(ctx, color);
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_circle(ctx, p, 4);
  } else {
    graphics_context_set_fill_color(ctx, color);
    graphics_fill_circle(ctx, p, 6);
  }
}

void graph_draw(GContext *ctx, GRect frame, const GraphSpec *spec) {
  const StationInfo *st = store_station();
  if (!st->valid) return;
  GRect plot = graph_plot_rect(frame);
  prv_draw_night(ctx, plot, spec);
  prv_draw_grid(ctx, frame, plot, st);
  prv_draw_ticks(ctx, frame, plot, spec);
  prv_draw_curve(ctx, plot, spec, st);
  bool dragging = spec->cursor != INT32_MIN;
  prv_draw_marker(ctx, plot, spec, st, spec->now, COLOR_NOW, dragging);
  prv_draw_events(ctx, plot, spec, st);
  if (dragging) prv_draw_marker(ctx, plot, spec, st, spec->cursor, GColorWhite, false);
}
