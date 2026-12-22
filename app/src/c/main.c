// Tide Pebble JP — watch app entry point.
#include "app.h"

static void prv_on_comm(int event) {
  day_window_on_comm(event);
  now_window_on_comm(event);
}

// Launch backlight (spec v0.1.1): keep the light on for the configured time after the app opens,
// then hand control back to the watch's own backlight setting.
static AppTimer *s_light_timer;

static void prv_light_done(void *data) {
  s_light_timer = NULL;
  light_enable(false);
}

static void prv_launch_light(void) {
  int s = store_config()->backlight_s;
  if (s <= 0) return;
  light_enable(true);
  s_light_timer = app_timer_register(s * 1000, prv_light_done, NULL);
}

static void prv_tick(struct tm *t, TimeUnits changed) {
  day_window_on_tick();
  now_window_on_tick();
}

int main(void) {
  store_init();
  fonts_init();
  prv_launch_light();
  day_window_push();
  whats_new_show_if_needed();
  comm_init(prv_on_comm);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick);
  app_event_loop();
  tick_timer_service_unsubscribe();
  if (s_light_timer) light_enable(false);
  glance_update();
  fonts_deinit();
}
