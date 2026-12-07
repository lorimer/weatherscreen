// Hardware pins, timing and visual constants.
#pragma once
#include <stdint.h>

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

#ifndef FW_BUILD
#define FW_BUILD "unreleased"
#endif

// ---- The panel this unit is built on -------------------------------------------------
// One of these is defined by the PlatformIO environment. The product board is the
// Elecrow CrowPanel 7.0" HMI; BOARD_WAVESHARE_7B is the original target, kept building
// in case a 7B turns up. Each board's own .cpp owns everything else about it.
// env:station passes -DBOARD_CROWPANEL_7. This fallback is for the host tests and the
// screen renderer, which compile the UI without a PlatformIO environment. A board .cpp
// cannot rely on it: its #ifdef is read before this header is included.
#if !defined(BOARD_WAVESHARE_7B) && !defined(BOARD_TDISPLAY_S3) && !defined(BOARD_CROWPANEL_7)
#define BOARD_CROWPANEL_7 1
#endif

#if defined(BOARD_WAVESHARE_7B)
// From Waveshare's 7B examples (github.com/waveshareteam/ESP32-S3-Touch-LCD-7B).
namespace pins {
constexpr int I2C_SDA = 8;
constexpr int I2C_SCL = 9;
constexpr int TOUCH_INT = 4;

constexpr int LCD_VSYNC = 3, LCD_HSYNC = 46, LCD_DE = 5, LCD_PCLK = 7;
// RGB565 data lines, bit 0 (B3) .. bit 15 (R7)
constexpr int LCD_DATA[16] = {14, 38, 18, 17, 10,       // B3..B7
                              39, 0, 45, 48, 47, 21,    // G2..G7
                              1, 2, 42, 41, 40};        // R3..R7

constexpr int SD_CLK = 12, SD_CMD = 11, SD_D0 = 13;     // SDMMC 1-bit
}  // namespace pins

namespace lcd {
constexpr int W = 1024, H = 600;
constexpr uint32_t PCLK_HZ = 30 * 1000 * 1000;
constexpr int HSYNC_PULSE = 162, HSYNC_BACK = 152, HSYNC_FRONT = 48;
constexpr int VSYNC_PULSE = 45, VSYNC_BACK = 13, VSYNC_FRONT = 3;
}  // namespace lcd

// IO expander (a CH32V003 running Waveshare's expander firmware) at I2C 0x24
namespace ioex {
constexpr uint8_t ADDR = 0x24;
constexpr uint8_t REG_MODE = 0x02, REG_OUT = 0x03, REG_IN = 0x04, REG_PWM = 0x05, REG_ADC = 0x06;
constexpr uint8_t PIN_TOUCH_RST = 1, PIN_BACKLIGHT = 2, PIN_LCD_RST = 3, PIN_SD_CS = 4,
                  PIN_USB_CAN_SEL = 5;  // 0 = USB, 1 = CAN
}  // namespace ioex

#else
// ---- Elecrow CrowPanel ESP32 HMI 7.0", module DIS08070H (the product board) ---------
// ESP32-S3-WROOM-1-N4R8: 4 MB flash, 8 MB octal PSRAM. Panel is 800x480 RGB565 driven
// by EK9716BD3 + EK73002ACGB. Pins and timings are from Elecrow's own V3.0 example,
// github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480, cross-checked against
// their LovyanGFX config and include/touch.h.
namespace pins {
constexpr int I2C_SDA = 19;    // shared by GT911, the PCA9557 and the I2C HY2.0 header
constexpr int I2C_SCL = 20;
constexpr int TOUCH_INT = -1;  // not on an ESP32 pin: it hangs off the PCA9557

constexpr int LCD_VSYNC = 40, LCD_HSYNC = 39, LCD_DE = 41, LCD_PCLK = 0;
// RGB565 data lines, bit 0 (B0) .. bit 15 (R4)
constexpr int LCD_DATA[16] = {15, 7, 6, 5, 4,           // B0..B4
                              9, 46, 3, 8, 16, 1,       // G0..G5
                              14, 21, 47, 48, 45};      // R0..R4

constexpr int LCD_BACKLIGHT = 2;                        // direct GPIO, not behind the expander
constexpr int SD_SCK = 12, SD_MOSI = 11, SD_MISO = 13, SD_CS = 10;  // TF slot is SPI here
}  // namespace pins

namespace lcd {
constexpr int W = 800, H = 480;
constexpr uint32_t PCLK_HZ = 15 * 1000 * 1000;
constexpr int HSYNC_PULSE = 48, HSYNC_BACK = 40, HSYNC_FRONT = 40;
constexpr int VSYNC_PULSE = 31, VSYNC_BACK = 13, VSYNC_FRONT = 1;
}  // namespace lcd

// PCA9557 8-bit I2C expander at 0x18. Only two lines are used, and the config register
// follows the chip convention: a 1 bit is an input, a 0 bit an output.
namespace ioex {
constexpr uint8_t ADDR = 0x18;
constexpr uint8_t REG_OUT = 0x01, REG_CONFIG = 0x03;
constexpr uint8_t PIN_RESET = 0;      // shared LCD + GT911 reset, active low
constexpr uint8_t PIN_TOUCH_INT = 1;  // held low through reset to select GT911 at 0x5D
}  // namespace ioex
#endif

constexpr uint8_t GT911_ADDR = 0x5D;

// ---- Behaviour -----------------------------------------------------------------------
namespace timing {
constexpr uint32_t WEATHER_REFRESH_MS = 15UL * 60 * 1000;
constexpr uint32_t WEATHER_RETRY_MS = 60UL * 1000;
constexpr uint32_t SENSOR_READ_MS = 60UL * 1000;          // read every minute (display)
constexpr uint32_t SENSOR_LOG_MS = 10UL * 60 * 1000;      // log every 10 minutes
// Without a sensor, pressure comes from the forecast. Log it on the same 30-minute grid
// the history graph is drawn on. Storage is not the constraint: a row is about 36 bytes,
// so this is ~1.7 kB a day, under 650 kB a year, on a card with gigabytes spare.
constexpr uint32_t API_PRESSURE_LOG_S = 30UL * 60;
constexpr uint32_t ANALYSIS_DEBOUNCE_MS = 3000;
constexpr uint32_t ANALYSIS_PERIOD_MS = 10UL * 60 * 1000;
constexpr uint32_t AP_FALLBACK_AFTER_MS = 30UL * 60 * 1000;
constexpr uint32_t SETTINGS_IDLE_MS = 3UL * 60 * 1000;    // settings screens return to main
constexpr uint32_t MAINT_HOLD_MS = 10UL * 1000;           // hold on the date/time to open settings
constexpr uint32_t STALE_AFTER_S = 60 * 60;               // show "updated ... ago" after 1 h
// Anything before this is not a real clock, it is an ESP32 that has not reached NTP yet
// (time() starts at the epoch). Never timestamp data with a time below it, and never
// compute an age from one: a forecast stamped at 0 and compared against now reads as
// "Offline 20793 days", which is what the station showed on 2026-12-05.
constexpr int64_t CLOCK_SANE_S = 1700000000;              // 2023-11-14, comfortably past
constexpr uint32_t TOUCH_MIN_MS = 40;                     // shorter contacts are glitches
// One health row every 5 minutes. It is a heartbeat as much as a measurement: a gap in
// the rows is the only record of downtime there is (events.h), so the interval sets how
// precisely the web dashboard can say when the unit lost power. A row is about 35 bytes,
// so this is ~10 kB a day and the file's cap holds about a month.
constexpr uint32_t HEALTH_EVERY_S = 5UL * 60;
}  // namespace timing

// ---- Colours (match the approved mockup) ---------------------------------------------
namespace col {
constexpr uint32_t BG = 0xF6F3EC, TEXT = 0x1C1B19, TEXT2 = 0x3D3A35, MUTED = 0x5A564E;
constexpr uint32_t RULE = 0xDDD6C8, AXIS = 0xCFC7B6, MIDLINE = 0xE4DED1;
constexpr uint32_t PRESSURE = 0x2B5F9E, PAIN = 0xB3261E, FALL_C = 0xA84B0C, RISE_C = 0x2B5F9E;
constexpr uint32_t KEY = 0xFFFFFF, KEY_SHADOW = 0xCFC7B6, KEY_ALT = 0xE6E0D3, ACCENT = 0x2B5F9E;
// 1..5, blue (least) to red (worst), travelling through purple, yellow and orange.
// Chosen by the user on 2026-12-05: the previous ramp "really just shows as blue and
// 3 purples, and red".
//
// Why the number's colour is per button rather than white throughout: a true yellow
// cannot carry white text. White on 0xF2C200 is about 1.5:1, which is unreadable, and
// insisting on white everywhere is exactly what produced the purples -- white text needs
// L* below 49, and inside that dark band the only "yellow" available is a muddy
// olive-gold. So the two light buttons take dark numbers and the three dark ones keep
// white. Every button clears 4.5:1 against its own text and yellow reaches 10.2:1,
// making it the most legible button on the strip rather than the worst.
//
// This ramp does not fall steadily in lightness the way the old one did (L* 46, 43, 80,
// 61, 42). That cue is no longer load-bearing: the severity is printed on the button as
// a numeral, so colour is not the only thing carrying it. Red/green is still avoided --
// there is no green here -- which was the user's call on 2026-11-07.
constexpr uint32_t PAIN_BTN[5]     = {0x1F6FC0, 0xBA15AA, 0xF2C200, 0xE8730C, 0xC0211C};
constexpr uint32_t PAIN_BTN_TXT[5] = {0xFFFFFF, 0xFFFFFF, 0x1C1B19, 0x1C1B19, 0xFFFFFF};
}  // namespace col
