// GT911 capacitive touch: register access and the invisible touch filter.
//
// Both product boards use a GT911 at 0x5D on the main I2C bus and speak exactly the
// same protocol; only the reset sequence that selects that address differs, and that
// stays in each board's own file. This holds everything they share, so the filter the
// user actually feels exists once rather than once per board.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace gt911 {

// Reads one filtered sample into `data`, for an LVGL pointer driver. `flipped` turns
// the coordinates 180 degrees to match a display that has been flipped in settings.
//
// The filter is deliberately invisible to the user:
//   - contacts shorter than timing::TOUCH_MIN_MS are glitches and never reach the UI;
//   - two or more simultaneous contacts (a palm, or gripping the case) suppress input
//     until every finger is lifted.
// Neither ever asks the user to be more careful, which was the whole point: accidental
// taps get fixed in the statistics, not by making the UI stricter.
void poll(lv_indev_data_t* data, bool flipped);

// Counters for the web status page.
uint32_t accepted();
uint32_t filtered();

}  // namespace gt911
