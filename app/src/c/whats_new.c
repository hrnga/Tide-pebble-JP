// "What's new" notice: shown once on the first launch after an update (spec: 更新後のお知らせ).
// The first release shows nothing (WHATS_NEW_TEXT is empty); to announce changes in a later
// version, bump WHATS_NEW_ID and set the text (English: the custom font has no other kanji).
#include "app.h"

#define P_WHATS_NEW_SEEN 30  // outside the range store.c resets
#define WHATS_NEW_ID 1
#define WHATS_NEW_TEXT ""

static Window *s_window;
static TextLayer *s_text;

static void prv_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  s_text = text_layer_create(GRect(8, 8, b.size.w - 16, b.size.h - 16));
  text_layer_set_background_color(s_text, GColorClear);
  text_layer_set_text_color(s_text, GColorWhite);
  text_layer_set_font(s_text, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  text_layer_set_text(s_text, "What's new\n\n" WHATS_NEW_TEXT "\n\nPress back to close");
  layer_add_child(root, text_layer_get_layer(s_text));
}

static void prv_unload(Window *window) {
  text_layer_destroy(s_text);
  window_destroy(s_window);
  s_window = NULL;
}

void whats_new_show_if_needed(void) {
  bool seen = persist_exists(P_WHATS_NEW_SEEN) && persist_read_int(P_WHATS_NEW_SEEN) >= WHATS_NEW_ID;
  persist_write_int(P_WHATS_NEW_SEEN, WHATS_NEW_ID);
  if (seen || WHATS_NEW_TEXT[0] == '\0') return;
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers) { .load = prv_load, .unload = prv_unload });
  window_stack_push(s_window, true);
}
