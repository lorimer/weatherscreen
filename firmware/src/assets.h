// The fonts and artwork, loaded off the microSD card at boot.
//
// They used to be C arrays compiled into the firmware. The CrowPanel has 4 MB of flash
// where the board this was designed for had 16 MB, and 525 KB of generated assets was
// most of what made a second OTA slot impossible -- so they moved to the card, which
// buys back remote updates with automatic rollback. docs/FLASH_BUDGET.md has the
// numbers; docs/SDCARD.md describes what has to be on the card.
//
// Every pointer below is valid from power-on: each starts out aimed at a built-in
// stand-in, so a unit with no card cannot produce a null font or image pointer, which
// LVGL would dereference. It shows the card diagnostic screen instead.
#pragma once
#include <lvgl.h>

namespace assets {

// The one list of what the firmware expects on the card. Both the declarations below
// and the load tables in assets.cpp come from here, so a name can only be added or
// renamed in one place -- and it has to match the file the generators write.
#define ASSET_FONTS(X)                                                        \
  X(atk_b131) X(atk_b50) X(atk_b38) X(atk_b31) X(atk_b27) X(atk_b23)          \
  X(atk_b22) X(atk_b17) X(atk_b16)                                            \
  X(atk_r27) X(atk_r23) X(atk_r22) X(atk_r19) X(atk_r16)

#define ASSET_IMAGES(X)                                                       \
  X(ic_clear_day_104) X(ic_clear_day_50)                                      \
  X(ic_clear_night_104) X(ic_clear_night_50)                                  \
  X(ic_partly_day_104) X(ic_partly_day_50)                                    \
  X(ic_partly_night_104) X(ic_partly_night_50)                                \
  X(ic_cloudy_104) X(ic_cloudy_50) X(ic_fog_104) X(ic_fog_50)                 \
  X(ic_drizzle_104) X(ic_drizzle_50) X(ic_rain_104) X(ic_rain_50)             \
  X(ic_snow_104) X(ic_snow_50) X(ic_thunder_104) X(ic_thunder_50)             \
  X(ic_arrow_down) X(ic_arrow_up) X(ic_arrow_right)                           \
  X(ic_logo_250) X(ic_wordmark_612)

#define ASSET_X_FONT(n) extern const lv_font_t* n;
#define ASSET_X_IMAGE(n) extern const lv_img_dsc_t* n;
ASSET_FONTS(ASSET_X_FONT)
ASSET_IMAGES(ASSET_X_IMAGE)
#undef ASSET_X_FONT
#undef ASSET_X_IMAGE

// Reads the card. Call once, after the display and storage are up and before any
// screen is built. Every file is checked against src/assets_manifest.h first, so this
// fails loudly on a stale or half-written card rather than crashing inside LVGL later.
bool begin();

bool ready();

// Why begin() failed, naming the file: "atk_b27.font: corrupt or from another build".
// Empty once loaded. This is what the diagnostic screen and the web status page show.
const char* error();

// Bytes read off the card, for the web status page.
uint32_t bytes_loaded();

}  // namespace assets
