// Renders the real UI code to PNG files on a PC so the layout can be checked
// against the mockup without hardware.  See build.sh.
#include <lvgl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "../../src/assets.h"
#include "../../src/config.h"
#include "../../src/ui.h"

static lv_color_t fb[lcd::W * lcd::H];
static lv_color_t buf[lcd::W * 100];
static bool pressed = false;
static lv_point_t pt{0, 0};

static void flush(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* px) {
  for (int y = a->y1; y <= a->y2; ++y)
    for (int x = a->x1; x <= a->x2; ++x) fb[y * lcd::W + x] = *px++;
  lv_disp_flush_ready(d);
}
static void read(lv_indev_drv_t*, lv_indev_data_t* d) {
  d->point = pt;
  d->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void run(int ms) {

  uint32_t t0 = millis();
  while (millis() - t0 < (uint32_t)ms) { lv_timer_handler(); usleep(5000); }
}
static void tap(int x, int y, int hold_ms = 120) {
  pt = {(lv_coord_t)x, (lv_coord_t)y};
  pressed = true; run(hold_ms); pressed = false; run(150);
}
static void save(const char* name) {
  lv_refr_now(nullptr);
  std::string p = std::string("out/") + name + ".ppm";
  FILE* f = fopen(p.c_str(), "wb");
  fprintf(f, "P6\n%d %d\n255\n", lcd::W, lcd::H);
  for (auto c : fb) {
    uint16_t v = c.full;
    unsigned char rgb[3] = {(unsigned char)(((v >> 11) & 0x1F) * 255 / 31), (unsigned char)(((v >> 5) & 0x3F) * 255 / 63),
                            (unsigned char)((v & 0x1F) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("wrote %s\n", p.c_str());
}

// LVGL's font loader accepts any structurally valid file, so a card holding the right
// names at the wrong sizes would load cleanly and quietly reflow every screen. These
// are the line heights the approved layout was measured against, so they are pinned
// rather than derived: a font regenerated at another size, or two files swapped on the
// card, changes one of these numbers and fails here.
//
// They are not a fixed fraction of the pixel size, because lv_font_conv takes ascent
// and descent from the glyphs a face actually contains. The big faces carry only
// digits (see tools/gen_fonts.sh), so they come out near 0.7x; the full-ASCII faces,
// which have descenders, come out at about 1.0x.
struct FontCheck {
  const char* name;
  const lv_font_t* font;
  int line_height;
};

static bool check_assets() {
  bool ok = true;
  const FontCheck fonts[] = {
      {"atk_b131", assets::atk_b131, 92}, {"atk_b50", assets::atk_b50, 36},
      {"atk_b38", assets::atk_b38, 26},   {"atk_b31", assets::atk_b31, 31},
      {"atk_b27", assets::atk_b27, 27},   {"atk_b23", assets::atk_b23, 23},
      {"atk_b22", assets::atk_b22, 22},   {"atk_b17", assets::atk_b17, 18},
      {"atk_b16", assets::atk_b16, 17},   {"atk_r27", assets::atk_r27, 27},
      {"atk_r23", assets::atk_r23, 23},   {"atk_r22", assets::atk_r22, 22},
      {"atk_r19", assets::atk_r19, 20},   {"atk_r16", assets::atk_r16, 16},
  };
  static_assert(sizeof fonts / sizeof fonts[0] == 14, "a font was added: pin its height");

  for (auto& f : fonts) {
    if (f.font->line_height != f.line_height) {
      fprintf(stderr, "%s: line_height %d, expected %d -- wrong file on the card?\n",
              f.name, (int)f.font->line_height, f.line_height);
      ok = false;
    }
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(f.font, &g, '0', 0)) {
      fprintf(stderr, "%s: no glyph for '0'\n", f.name);
      ok = false;
    }
  }

  // The images carry their own dimensions, so a wrong one is caught outright.
  const struct {
    const char* name;
    const lv_img_dsc_t* img;
    int side;
  } sized[] = {
      {"ic_logo_250", assets::ic_logo_250, 250},
      {"ic_clear_day_104", assets::ic_clear_day_104, 104},
      {"ic_clear_day_50", assets::ic_clear_day_50, 50},
      {"ic_arrow_up", assets::ic_arrow_up, 22},
  };
  for (auto& s : sized)
    if (s.img->header.w != s.side || s.img->header.h != s.side) {
      fprintf(stderr, "%s: loaded %dx%d, expected %dx%d\n", s.name, s.img->header.w,
              s.img->header.h, s.side, s.side);
      ok = false;
    }
  return ok;
}

int main() {
  lv_init();
  static lv_disp_draw_buf_t db;
  lv_disp_draw_buf_init(&db, buf, nullptr, lcd::W * 100);
  static lv_disp_drv_t dd;
  lv_disp_drv_init(&dd);
  dd.hor_res = lcd::W; dd.ver_res = lcd::H; dd.flush_cb = flush; dd.draw_buf = &db;
  lv_disp_drv_register(&dd);
  static lv_indev_drv_t id;
  lv_indev_drv_init(&id);
  id.type = LV_INDEV_TYPE_POINTER; id.read_cb = read;
  lv_indev_drv_register(&id);

  // The real loader, against the real files. Nothing below draws anything legible
  // without it, so a bad or missing firmware/assets is a failure, not a blank frame.
  if (!assets::begin()) {
    fprintf(stderr, "assets: %s\n  run tools/gen_assets.sh\n", assets::error());
    return 1;
  }
  if (!check_assets()) return 1;
  printf("assets: %u bytes loaded and checked\n", (unsigned)assets::bytes_loaded());

  // The boot screen. This is exactly where the missing-glyph bug hid for a month: the
  // wordmark was drawn with assets::atk_b50, a digits-only font, so every letter came
  // out as a box on the real panel -- and nothing here ever rendered the boot screen to
  // catch it. Captured after the reveal completes (T_WORD_IN + T_WORD = 1000 ms) and
  // before it hands over at T_HOLD = 1900 ms.
  ui::detail::show_boot(+[] {});
  run(1400);
  save("0_boot");

  ui::show_main();
  run(200);
  save("1_main");

  // Press "3" and capture the check-mark feedback.
  pt = {752, 240}; pressed = true; run(120); save("2_main_tap_feedback"); pressed = false; run(1300);
  save("3_main_after_feedback");

  ui::show_setup_first_time();
  run(600);
  save("4_setup_wifi_list");
  tap(313, 104);  // first network
  run(200);
  save("5_setup_wifi_password");

  ui::show_maintenance();
  run(200);
  save("6_maintenance");
  return 0;
}
