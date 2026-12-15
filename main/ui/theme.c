#include "theme.h"
#include "font_policy.h"
#include "theme_palette.h"
#include "theme_widgets.h"

// Mutable font copies with icon fallbacks
static lv_font_t font_small;
static lv_font_t font_medium;
// Mutable copies of the nearest-size baked BIP39-Chinese font, re-pointed
// to this board's actual icon font below (the baked copy's own .fallback
// is fixed at a possibly-different size -- see bake_bip39_zh_font.py).
static lv_font_t zh_small;
static lv_font_t zh_medium;

// Cached screen dimensions and derived sizes (set once in theme_init)
static int32_t scr_w;
static int32_t scr_h;
static int32_t scr_min_dim;
static int sz_button_width;
static int sz_button_height;
static int sz_button_spacing;
static int sz_default_padding;
static int sz_min_touch;
static int sz_corner_button_width;
static int sz_corner_button_height;
static int sz_small_padding;
static int sz_logo;
static int sz_key_gap;
static int sz_slider_height;
static int sz_slider_knob_pad;

typedef struct {
  const lv_font_t *text;
  const lv_font_t *icon;
} theme_font_pair_t;

// Icon font includes and font_pair_for_size() are generated from the
// tools/bake_icons.py SIZES list. Retune fonts via tools/derive_font_sizes.py,
// never here.
#include "assets/icons_fonts.h"
// BIP39 Chinese wordlist subset font (see tools/bake_bip39_zh_font.py).
// Only baked at a couple of sizes (see that script's SIZES override where
// it's invoked), so bip39_zh_font_for_size() below returns the nearest
// one; theme_init() re-points its mutable copy's own .fallback at this
// board's actual icon font, since the baked copy's is fixed to whichever
// (possibly different) size it was generated at.
#include "assets/bip39_zh_fonts.h"

void theme_init(void) {
  scr_w = lv_disp_get_hor_res(NULL);
  scr_h = lv_disp_get_ver_res(NULL);
  scr_min_dim = scr_w < scr_h ? scr_w : scr_h;

  // All sizes scale with min_dim, the shorter axis: in portrait it is the width
  // (so portrait boards keep their sizes), while on landscape it caps paddings
  // and controls to the short side rather than letting the wide axis bloat
  // them.
  sz_button_width = scr_min_dim * 5 / 24;    // 150
  sz_button_height = scr_min_dim * 5 / 36;   // 100
  sz_button_spacing = scr_min_dim / 36;      //  20
  sz_default_padding = scr_min_dim / 24;     //  30
  sz_min_touch = scr_min_dim / 8;            //  90
  sz_corner_button_width = scr_min_dim / 6;  // 120
  sz_corner_button_height = scr_min_dim / 8; //  90
  sz_small_padding = scr_min_dim / 72;       //  10
  sz_logo = scr_min_dim * 5 / 18;            // 200
  sz_key_gap = scr_min_dim / 120;            //   6
  sz_slider_height = scr_min_dim / 36;       //  20
  // Grows the knob to min_touch: track + 2 * pad == sz_min_touch
  sz_slider_knob_pad = (sz_min_touch - sz_slider_height) / 2; // 35

  ui_font_policy_t policy = ui_font_policy_for_display(scr_w, scr_h);
  theme_font_pair_t small = font_pair_for_size(policy.small_px);
  theme_font_pair_t medium = font_pair_for_size(policy.medium_px);

  zh_small = *bip39_zh_font_for_size(policy.small_px);
  zh_small.fallback = small.icon;
  font_small = *small.text;
  font_small.fallback = &zh_small;

  zh_medium = *bip39_zh_font_for_size(policy.medium_px);
  zh_medium.fallback = medium.icon;
  font_medium = *medium.text;
  font_medium.fallback = &zh_medium;

  theme_widgets_init();
}

lv_color_t bg_color(void) { return COLOR_BG; }

lv_color_t primary_color(void) { return COLOR_WHITE; }

lv_color_t secondary_color(void) { return COLOR_GRAY; }

lv_color_t highlight_color(void) { return COLOR_ORANGE; }

lv_color_t disabled_color(void) { return COLOR_SURFACE; }

lv_color_t panel_color(void) { return COLOR_PANEL; }

lv_color_t error_color(void) { return COLOR_RED; }

// Action-choice colors: green encourages a choice, red discourages it. The
// label ("Yes"/"No") is independent of which choice is encouraged — e.g. a
// danger dialog encourages "No" and discourages "Yes".
lv_color_t encourage_color(void) { return COLOR_GREEN; }

lv_color_t discourage_color(void) { return COLOR_RED; }

// State/value color: green for a good value (battery level, password strength,
// change outputs, etc.).
lv_color_t good_color(void) { return COLOR_GREEN; }

lv_color_t accent_color(void) { return COLOR_CYAN; }

// Theme fonts
const lv_font_t *theme_font_small(void) { return &font_small; }

const lv_font_t *theme_font_medium(void) { return &font_medium; }

int theme_screen_width(void) { return scr_w; }
int theme_screen_height(void) { return scr_h; }
int theme_min_dim(void) { return scr_min_dim; }
bool theme_is_landscape(void) { return scr_w >= scr_h; }
bool theme_is_compact_display(void) { return scr_min_dim < 480 || scr_h < 600; }

int theme_button_width(void) { return sz_button_width; }
int theme_button_height(void) { return sz_button_height; }
int theme_button_spacing(void) { return sz_button_spacing; }
int theme_default_padding(void) { return sz_default_padding; }
int theme_min_touch_size(void) { return sz_min_touch; }
int theme_corner_button_width(void) { return sz_corner_button_width; }
int theme_corner_button_height(void) { return sz_corner_button_height; }
int theme_small_padding(void) { return sz_small_padding; }
int theme_logo_size(void) { return sz_logo; }
int theme_key_gap(void) { return sz_key_gap; }
int theme_slider_height(void) { return sz_slider_height; }
int theme_slider_knob_pad(void) { return sz_slider_knob_pad; }
