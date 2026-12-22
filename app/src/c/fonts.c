// Custom fonts: ASCII + the 31 kanji/kana the screens use (resources/fonts, Noto Sans CJK JP Bold
// subset). Each pixel size is a separate resource; sizes are loaded on first use and the ones the
// current text size step no longer uses are unloaded.
#include "app.h"

#define SIZE_COUNT 9
static const uint8_t SIZES[SIZE_COUNT] = { 10, 12, 14, 15, 16, 17, 20, 24, 40 };
static const uint32_t RESOURCES[SIZE_COUNT] = {
  RESOURCE_ID_FONT_JP_10, RESOURCE_ID_FONT_JP_12, RESOURCE_ID_FONT_JP_14, RESOURCE_ID_FONT_JP_15,
  RESOURCE_ID_FONT_JP_16, RESOURCE_ID_FONT_JP_17, RESOURCE_ID_FONT_JP_20, RESOURCE_ID_FONT_JP_24,
  RESOURCE_ID_FONT_JP_40,
};

// Pixel size per role for text size steps standard / large / extra large (spec: 文字の大きさ).
static const uint8_t ROLE_SIZES[FR_COUNT][3] = {
  [FR_HEADER] = { 14, 14, 14 },
  [FR_CLOCK] = { 24, 24, 24 },
  [FR_EVENT] = { 12, 16, 20 },
  [FR_TICK] = { 10, 12, 14 },
  [FR_SUN] = { 12, 14, 16 },
  [FR_STATION] = { 12, 12, 12 },
  [FR_NOW_LEVEL] = { 40, 40, 40 },
  [FR_NOW_SUB] = { 15, 15, 15 },
  [FR_NOW_EVENT] = { 17, 20, 24 },
  [FR_NOW_SMALL] = { 12, 14, 16 },
  [FR_MESSAGE] = { 17, 17, 17 },
};

static GFont s_fonts[SIZE_COUNT];
static int s_step;

static int prv_index(uint8_t size) {
  for (int i = 0; i < SIZE_COUNT; i++) {
    if (SIZES[i] == size) return i;
  }
  return 0;
}

GFont font_get(FontRole role) {
  int i = prv_index(ROLE_SIZES[role][s_step]);
  if (!s_fonts[i]) s_fonts[i] = fonts_load_custom_font(resource_get_handle(RESOURCES[i]));
  return s_fonts[i];
}

int font_px(FontRole role) {
  return ROLE_SIZES[role][s_step];
}

void fonts_set_size_step(int step) {
  s_step = step;
  for (int i = 0; i < SIZE_COUNT; i++) {
    if (!s_fonts[i]) continue;
    bool used = false;
    for (int r = 0; r < FR_COUNT; r++) {
      if (ROLE_SIZES[r][step] == SIZES[i]) used = true;
    }
    if (!used) {
      fonts_unload_custom_font(s_fonts[i]);
      s_fonts[i] = NULL;
    }
  }
}

void fonts_init(void) {
  s_step = store_text_size();
}

void fonts_deinit(void) {
  for (int i = 0; i < SIZE_COUNT; i++) {
    if (s_fonts[i]) fonts_unload_custom_font(s_fonts[i]);
    s_fonts[i] = NULL;
  }
}
