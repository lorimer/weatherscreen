// The screen a station shows when it cannot read its fonts and artwork off the card.
//
// Everything the real screens draw with now lives on the microSD card (see assets.h),
// so a missing or stale card means there is nothing to draw the weather with. The one
// thing this screen must not do is draw with those assets: it uses the Montserrat faces
// that LVGL compiles in, which is why it looks nothing like the rest of the product.
//
// It is written for whoever is standing in front of the station -- which may well be
// the person it was built for, not the person who maintains it. So: what is wrong, in
// one line; what to do about it; and, because the maintainer is usually not in the
// house, the address that still answers. Software updates keep working in this state,
// which is the whole reason the assets were moved to the card.
#include "assets.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "ui.h"
#include "ui_common.h"

namespace ui {
namespace detail {
namespace {

lv_obj_t* fault_scr = nullptr;
lv_obj_t* addr_lbl = nullptr;

// The address line is the only thing that changes: this screen goes up before Wi-Fi
// has connected, so it starts out with nothing useful to say.
void tick(lv_timer_t*) {
  if (!addr_lbl) return;
  String s;
  if (net::connected())
    s = "Updates still work at  http://" + settings::hostname() + ".local  (" + net::ip() + ")";
  else if (net::ap_active())
    s = "Join the Wi-Fi network  " + net::ap_name() + "  to set this up";
  else
    s = "Looking for Wi-Fi...";
  lv_label_set_text(addr_lbl, s.c_str());
}

lv_obj_t* line(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* text) {
  lv_obj_t* l = label(parent, font, color, text);
  lv_obj_set_width(l, lcd::W - 120);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}

}  // namespace

void show_card_fault() {
  fault_scr = screen();
  lv_scr_load(fault_scr);

  lv_obj_t* col = column(fault_scr, 22);
  lv_obj_align(col, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_pad_all(col, 0, 0);

  line(col, &lv_font_montserrat_48, col::TEXT, "Memory card problem");

  // The loader's own words, naming the file. A maintainer reading this over a photo
  // from the other end of a phone call needs the file name, not a tidier sentence.
  line(col, &lv_font_montserrat_28, col::FALL_C, assets::error());

  char what[160];
  snprintf(what, sizeof what,
           "The screen reads its fonts and pictures from the card (%s). "
           "Switch the station off, push the card in firmly, and switch it on again.",
           storage::medium());
  line(col, &lv_font_montserrat_28, col::MUTED, what);

  addr_lbl = line(col, &lv_font_montserrat_28, col::MUTED, "Looking for Wi-Fi...");
  lv_timer_create(tick, 2000, nullptr);
  tick(nullptr);
}

}  // namespace detail
}  // namespace ui
