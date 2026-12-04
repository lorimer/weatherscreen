// Hardware pins, timing and visual constants.
#pragma once
#include <stdint.h>

#ifndef FW_VERSION
#define FW_VERSION "dev"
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
constexpr uint32_t TOUCH_MIN_MS = 40;                     // shorter contacts are glitches
}  // namespace timing

// ---- Colours (match the approved mockup) ---------------------------------------------
namespace col {
constexpr uint32_t BG = 0xF6F3EC, TEXT = 0x1C1B19, TEXT2 = 0x3D3A35, MUTED = 0x5A564E;
constexpr uint32_t RULE = 0xDDD6C8, AXIS = 0xCFC7B6, MIDLINE = 0xE4DED1;
constexpr uint32_t PRESSURE = 0x2B5F9E, PAIN = 0xB3261E, FALL_C = 0xA84B0C, RISE_C = 0x2B5F9E;
constexpr uint32_t KEY = 0xFFFFFF, KEY_SHADOW = 0xCFC7B6, KEY_ALT = 0xE6E0D3, ACCENT = 0x2B5F9E;
// 1..5, blue (least) to red (worst). Lightness falls about 2.4 L* a step as well as
// the hue turning, so the scale is still readable if the colours are not: red/green is
// the pair most often confused, and these buttons are for an elderly user. White text
// clears 4.5:1 on all five (5.0 at the blue end, 7.2 at the red).
// The route is cool to warm through a desaturated middle rather than straight through
// magenta, which reads as a severity scale instead of a rainbow.
constexpr uint32_t PAIN_BTN[5] = {0x4270B1, 0x736191, 0x7D5872, 0x9B3D57, 0xAB1D19};
}  // namespace col
