// App glance (launcher summary): the next high/low water, e.g. "High 12:32 1.34m".
// When the app closes, up to 10 upcoming high/low waters are registered as timed slices, so the
// launcher switches to the next one as each passes without waking the app. After the last one it
// shows "Open app to update". Glances use the system font, so the text is English.
#include "app.h"

#define JST_2000_UNIX 946652400
#define MAX_SLICES 10

static char s_text[MAX_SLICES][28];

static void prv_reload(AppGlanceReloadSession *session, size_t limit, void *context) {
  int32_t now = now_jst_min();
  TideEvent ev[MAX_SLICES];
  int32_t et[MAX_SLICES];
  int n = store_events_after(now, ev, et, MAX_SLICES);
  if ((size_t)n > limit) n = (int)limit;
  time_t start = time(NULL);
  for (int i = 0; i < n; i++) {
    char hm[8];
    format_hm(hm, sizeof(hm), (int)(et[i] % MIN_PER_DAY), true);
    int a = ev[i].h < 0 ? -ev[i].h : ev[i].h;
    snprintf(s_text[i], sizeof(s_text[i]), "%s %s %s%d.%02dm", ev[i].high ? "High" : "Low", hm,
             ev[i].h < 0 ? "-" : "", a / 100, a % 100);
    time_t expires = (time_t)et[i] * 60 + JST_2000_UNIX;
    AppGlanceSlice slice = {
      .layout = { .icon = APP_GLANCE_SLICE_DEFAULT_ICON, .subtitle_template_string = s_text[i] },
      .expiration_time = expires,
    };
    if (expires <= start) continue;
    app_glance_add_slice(session, slice);
  }
  if ((size_t)n < limit) {
    AppGlanceSlice last = {
      .layout = { .icon = APP_GLANCE_SLICE_DEFAULT_ICON, .subtitle_template_string = "Open app to update" },
      .expiration_time = APP_GLANCE_SLICE_NO_EXPIRATION,
    };
    app_glance_add_slice(session, last);
  }
}

void glance_update(void) {
  app_glance_reload(prv_reload, NULL);
}
