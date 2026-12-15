// Mnemonic QR Code Backup Page

#include "mnemonic_qr.h"
#include "../../../core/base43.h"
#include "../../../core/key.h"
#include "../../../qr/seedqr.h"
#include "../../../ui/dialog.h"
#include "../../../ui/input_helpers.h"
#include "../../../ui/qr_grid_view.h"
#include "../../../ui/theme_widgets.h"
#include "../../../utils/bip39_lang.h"
#include "../../../utils/secure_mem.h"
#include "secure_memory.h"
#include "../../../utils/session_cleanup.h"
#include "../../shared/kef_encrypt_page.h"
#include <lvgl.h>
#include <stdlib.h>

#define PORTRAIT_CONTROL_WIDTH_PCT 70

typedef enum {
  QR_TYPE_PLAINTEXT = 0,
  QR_TYPE_SEEDQR = 1,
  QR_TYPE_COMPACT_SEEDQR = 2,
  QR_TYPE_ENCRYPTED = 3
} qr_type_t;

static struct {
  lv_obj_t *screen;
  lv_obj_t *back_button;
  lv_obj_t *qr_type_dropdown;
  lv_obj_t *view_dropdown;
  lv_obj_t *lang_toggle_btn;
  lv_obj_t *lang_toggle_label;
  ui_qr_grid_view_t *qr_view;
  void (*return_callback)(void);

  char *mnemonic_data;
  /* Translated view of mnemonic_data for the Plaintext QR only -- see
   * rebuild_display_mnemonic(). SeedQR/CompactSeedQR/Encrypted stay
   * entropy-based and untranslated regardless of this. */
  bip39_lang_t qr_display_lang;
  char *mnemonic_display_data;
  char *seedqr_data;
  unsigned char *compact_seedqr_data;
  size_t compact_seedqr_len;
  char *encrypted_qr_data;

  qr_type_t current_qr_type;
  qr_type_t previous_qr_type;
} s;

/* Rebuilds mnemonic_display_data from mnemonic_data in qr_display_lang.
 * Never touches mnemonic_data itself, so SeedQR/CompactSeedQR (derived from
 * mnemonic_data directly, once, in mnemonic_qr_page_create) are unaffected
 * by this display-only toggle. */
static void rebuild_display_mnemonic(void) {
  SECURE_FREE_STRING(s.mnemonic_display_data);
  if (!s.mnemonic_data)
    return;

  char *buf = kern_secret_alloc(BIP39_LANG_MAX_MNEMONIC_LEN);
  if (!buf)
    return;

  if (!bip39_lang_translate_to(s.mnemonic_data, s.qr_display_lang, buf,
                               BIP39_LANG_MAX_MNEMONIC_LEN)) {
    /* Shouldn't fail for a mnemonic that already loaded successfully;
     * fall back to the original rather than showing nothing. */
    SECURE_FREE_BUFFER(buf, BIP39_LANG_MAX_MNEMONIC_LEN);
    return;
  }
  s.mnemonic_display_data = buf;
}

/* The text actually fed to the Plaintext QR encoder: the translated view
 * once it exists, else the original. */
static const char *plaintext_qr_data(void) {
  return s.mnemonic_display_data ? s.mnemonic_display_data : s.mnemonic_data;
}

/* The language toggle only applies to the Plaintext QR. */
static void sync_lang_toggle(void) {
  if (!s.lang_toggle_btn)
    return;
  if (s.current_qr_type == QR_TYPE_PLAINTEXT)
    lv_obj_clear_flag(s.lang_toggle_btn, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(s.lang_toggle_btn, LV_OBJ_FLAG_HIDDEN);
}

static void update_qr_code(void) {
  if (!s.qr_view)
    return;

  if (s.current_qr_type == QR_TYPE_COMPACT_SEEDQR) {
    if (s.compact_seedqr_data && s.compact_seedqr_len > 0)
      ui_qr_grid_view_set_binary(s.qr_view, s.compact_seedqr_data,
                                 s.compact_seedqr_len);
  } else if (s.current_qr_type == QR_TYPE_ENCRYPTED) {
    if (s.encrypted_qr_data)
      ui_qr_grid_view_set_text(s.qr_view, s.encrypted_qr_data);
  } else {
    const char *data = (s.current_qr_type == QR_TYPE_PLAINTEXT)
                           ? plaintext_qr_data()
                       : (s.current_qr_type == QR_TYPE_SEEDQR) ? s.seedqr_data
                                                               : NULL;
    if (data)
      ui_qr_grid_view_set_text(s.qr_view, data);
  }
}

static void back_cb(lv_event_t *e) {
  (void)e;
  if (s.return_callback)
    s.return_callback();
}

static void lang_toggle_cb(lv_event_t *e) {
  (void)e;
  s.qr_display_lang =
      (s.qr_display_lang == BIP39_LANG_ZH) ? BIP39_LANG_EN : BIP39_LANG_ZH;
  rebuild_display_mnemonic();
  /* Label always shows the language a tap would switch *to*. */
  if (s.lang_toggle_label)
    lv_label_set_text(s.lang_toggle_label,
                      s.qr_display_lang == BIP39_LANG_ZH ? "EN" : "ZH");
  if (s.current_qr_type == QR_TYPE_PLAINTEXT)
    update_qr_code();
}

static void view_mode_cb(lv_event_t *e) {
  ui_qr_view_mode_t mode =
      (ui_qr_view_mode_t)lv_dropdown_get_selected(lv_event_get_target(e));
  ui_qr_grid_view_set_mode(s.qr_view, mode);
}

/* ---------- Encrypted QR flow (via kef_encrypt_page) ---------- */

static void encrypt_return_cb(void) {
  kef_encrypt_page_destroy();
  s.current_qr_type = s.previous_qr_type;
  lv_dropdown_set_selected(s.qr_type_dropdown, (uint32_t)s.current_qr_type);
  sync_lang_toggle();
}

static void encrypt_success_cb(const char *id, const uint8_t *envelope,
                               size_t len) {
  (void)id;
  char *b43 = NULL;
  size_t b43_len = 0;
  if (!base43_encode(envelope, len, &b43, &b43_len)) {
    kef_encrypt_page_destroy();
    dialog_show_error_timeout("Encoding failed", NULL, 0);
    s.current_qr_type = s.previous_qr_type;
    lv_dropdown_set_selected(s.qr_type_dropdown, (uint32_t)s.current_qr_type);
    sync_lang_toggle();
    return;
  }

  kef_encrypt_page_destroy();
  SECURE_FREE_STRING(s.encrypted_qr_data);
  s.encrypted_qr_data = b43;

  s.current_qr_type = QR_TYPE_ENCRYPTED;
  lv_dropdown_set_selected(s.qr_type_dropdown, 3);
  sync_lang_toggle();
  update_qr_code();
}

static void start_encrypted_flow(void) {
  s.previous_qr_type = s.current_qr_type;

  if (!s.compact_seedqr_data || s.compact_seedqr_len == 0) {
    dialog_show_error_timeout("No data to encrypt", NULL, 0);
    return;
  }

  kef_encrypt_page_create(lv_screen_active(), encrypt_return_cb,
                          encrypt_success_cb, s.compact_seedqr_data,
                          s.compact_seedqr_len, NULL, true);
}

static void dropdown_cb(lv_event_t *e) {
  uint32_t sel = lv_dropdown_get_selected(lv_event_get_target(e));
  if (sel == 3) {
    /* Encrypted: always trigger fresh flow (new GCM IV each time) */
    start_encrypted_flow();
    return;
  }
  qr_type_t new_type = (sel == 0)   ? QR_TYPE_PLAINTEXT
                       : (sel == 1) ? QR_TYPE_SEEDQR
                                    : QR_TYPE_COMPACT_SEEDQR;
  if (new_type != s.current_qr_type) {
    s.current_qr_type = new_type;
    sync_lang_toggle();
    update_qr_code();
  }
}

void mnemonic_qr_page_create(lv_obj_t *parent, void (*return_cb)(void)) {
  session_cleanup_register(mnemonic_qr_page_destroy);
  if (!parent || !key_is_loaded())
    return;

  secure_memzero(&s, sizeof(s));
  s.return_callback = return_cb;

  if (!key_get_mnemonic(&s.mnemonic_data) || !s.mnemonic_data) {
    dialog_show_error_timeout("Not enough internal RAM for mnemonic", return_cb,
                              0);
    return;
  }

  s.qr_display_lang = bip39_lang_detect(s.mnemonic_data);
  rebuild_display_mnemonic();

  s.seedqr_data = mnemonic_to_seedqr(s.mnemonic_data);
  s.compact_seedqr_data =
      mnemonic_to_compact_seedqr(s.mnemonic_data, &s.compact_seedqr_len);
  if (!s.seedqr_data || !s.compact_seedqr_data) {
    SECURE_FREE_STRING(s.mnemonic_data);
    SECURE_FREE_STRING(s.mnemonic_display_data);
    SECURE_FREE_STRING(s.seedqr_data);
    SECURE_FREE_BUFFER(s.compact_seedqr_data, s.compact_seedqr_len);
    s.compact_seedqr_len = 0;
    dialog_show_error_timeout("Not enough internal RAM for mnemonic", return_cb,
                              0);
    return;
  }

  s.current_qr_type = QR_TYPE_PLAINTEXT;

  s.screen = lv_obj_create(parent);
  lv_obj_set_size(s.screen, LV_PCT(100), LV_PCT(100));
  theme_apply_screen(s.screen);
  lv_obj_clear_flag(s.screen, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(s.screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s.screen, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_all(s.screen, theme_default_padding(), 0);
  lv_obj_set_style_pad_gap(s.screen, theme_default_padding(), 0);
  // Top control row doubles as the page title; pull it up to small_padding so
  // it lines up with the overlaid back button (which sits there on parent).
  lv_obj_set_style_pad_top(s.screen, theme_small_padding(), 0);

  bool portrait = theme_screen_height() > theme_screen_width();
  int32_t ctrl_h = theme_min_touch_size();
  int32_t ctrl_gap = theme_small_padding();
  int32_t ctrl_w_pct = portrait ? PORTRAIT_CONTROL_WIDTH_PCT : 40;

  lv_obj_t *top_bar = lv_obj_create(s.screen);
  lv_obj_set_size(top_bar, LV_PCT(100),
                  portrait ? (ctrl_h * 2 + ctrl_gap) : ctrl_h);
  theme_apply_transparent_container(top_bar);
  lv_obj_set_flex_flow(top_bar,
                       portrait ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
  // Landscape lays the dropdowns in a row; right-align them so they clear the
  // back button overlaid at the top-left rather than centering under it.
  lv_obj_set_flex_align(top_bar,
                        portrait ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_END,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_gap(top_bar, ctrl_gap, 0);
  lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);

  s.back_button = ui_create_back_button(parent, back_cb);

  // Overlaid on `parent`, like back_button, so it doesn't disturb top_bar's
  // flex sizing that the QR view depends on. Opposite corner from
  // back_button.
  s.lang_toggle_btn = theme_create_button(parent, NULL, false);
  lv_obj_set_size(s.lang_toggle_btn, theme_corner_button_width(),
                  theme_corner_button_height());
  lv_obj_align(s.lang_toggle_btn, LV_ALIGN_TOP_RIGHT, -theme_small_padding(),
               theme_small_padding());
  lv_obj_add_event_cb(s.lang_toggle_btn, lang_toggle_cb, LV_EVENT_CLICKED,
                      NULL);

  s.lang_toggle_label = lv_label_create(s.lang_toggle_btn);
  lv_label_set_text(s.lang_toggle_label,
                    s.qr_display_lang == BIP39_LANG_ZH ? "EN" : "ZH");
  lv_obj_set_style_text_color(s.lang_toggle_label, highlight_color(), 0);
  lv_obj_set_style_text_font(s.lang_toggle_label, theme_font_medium(), 0);
  lv_obj_center(s.lang_toggle_label);
  sync_lang_toggle();

  s.qr_type_dropdown = theme_create_dropdown(
      top_bar, "Plaintext\nSeedQR\nCompact SeedQR\nEncrypted");
  lv_obj_set_size(s.qr_type_dropdown, LV_PCT(ctrl_w_pct), ctrl_h);
  lv_obj_add_event_cb(s.qr_type_dropdown, dropdown_cb, LV_EVENT_VALUE_CHANGED,
                      NULL);

  s.view_dropdown = theme_create_dropdown(top_bar, "Standard\nRegions\nZoomed");
  lv_obj_set_size(s.view_dropdown, LV_PCT(ctrl_w_pct), ctrl_h);
  lv_obj_add_event_cb(s.view_dropdown, view_mode_cb, LV_EVENT_VALUE_CHANGED,
                      NULL);

  lv_obj_t *content_area = lv_obj_create(s.screen);
  lv_obj_set_size(content_area, LV_PCT(100), LV_PCT(100));
  theme_apply_transparent_container(content_area);
  lv_obj_set_flex_grow(content_area, 1);
  lv_obj_clear_flag(content_area, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(content_area, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(content_area, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_update_layout(s.screen);
  s.qr_view = ui_qr_grid_view_create(content_area);
  if (!s.qr_view) {
    dialog_show_error_timeout("Not enough memory", return_cb, 0);
    return;
  }
  update_qr_code();
}

void mnemonic_qr_page_show(void) { ui_show(s.screen); }

void mnemonic_qr_page_hide(void) { ui_hide(s.screen); }

void mnemonic_qr_page_destroy(void) {
  session_cleanup_unregister(mnemonic_qr_page_destroy);
  kef_encrypt_page_destroy();

  ui_qr_grid_view_destroy(s.qr_view);

  SECURE_FREE_STRING(s.mnemonic_data);
  SECURE_FREE_STRING(s.mnemonic_display_data);
  SECURE_FREE_STRING(s.seedqr_data);
  SECURE_FREE_BUFFER(s.compact_seedqr_data, s.compact_seedqr_len);
  SECURE_FREE_STRING(s.encrypted_qr_data);

  if (s.back_button)
    lv_obj_del(s.back_button);
  if (s.lang_toggle_btn)
    lv_obj_del(s.lang_toggle_btn); /* also deletes lang_toggle_label */
  if (s.screen)
    lv_obj_del(s.screen);

  secure_memzero(&s, sizeof(s));
}
