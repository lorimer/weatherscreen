// Board layer for the Elecrow CrowPanel ESP32 HMI 7.0" (module DIS08070H), the board
// this unit is built on. 800x480 RGB565 panel, GT911 touch, PCA9557 reset expander,
// TF card on SPI, backlight on a plain GPIO.
//
// Differences from the Waveshare 7B that matter when reading this next to board.cpp:
//   - the expander is a stock PCA9557 at 0x18 and drives only reset lines, so the
//     backlight is PWM on GPIO 2 here rather than a register write;
//   - the card slot is SPI, not SDMMC, and has no chip-select behind the expander;
//   - the panel is 800x480 at a 15 MHz pixel clock, which is slow enough that the
//     bounce buffer matters less, but it is kept for the same tearing reasons.
#ifdef BOARD_CROWPANEL_7

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <lvgl.h>

#include "board.h"
#include "config.h"
#include "gt911.h"

namespace board {
namespace {

esp_lcd_panel_handle_t panel = nullptr;
SemaphoreHandle_t lv_mutex = nullptr;
uint8_t bl_percent = 100;
bool flipped = false;
bool sd_ok = false;

SPIClass sd_spi(HSPI);

lv_disp_draw_buf_t draw_buf;
lv_disp_drv_t disp_drv;
lv_indev_drv_t indev_drv;

// ---------------------------------------------------------------- PCA9557 expander
bool pca_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ioex::ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool pca_read(uint8_t reg, uint8_t* val) {
  Wire.beginTransmission(ioex::ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)ioex::ADDR, 1) != 1) return false;
  *val = Wire.read();
  return true;
}

// Read-modify-write, because the two lines we drive share a register with six we must
// not disturb.
void pca_set_mode(uint8_t pin, bool input) {
  uint8_t cfg = 0xFF;
  if (!pca_read(ioex::REG_CONFIG, &cfg)) return;
  cfg = input ? (cfg | (1u << pin)) : (cfg & ~(1u << pin));
  pca_write(ioex::REG_CONFIG, cfg);
}

void pca_set_state(uint8_t pin, bool high) {
  uint8_t out = 0;
  if (!pca_read(ioex::REG_OUT, &out)) return;
  out = high ? (out | (1u << pin)) : (out & ~(1u << pin));
  pca_write(ioex::REG_OUT, out);
}

// Releases the panel and the touch controller from reset together. Holding the touch
// interrupt line low across the rising edge of reset is what makes the GT911 answer at
// 0x5D instead of 0x14, so the order and the delays here are load-bearing. Elecrow
// added this sequence in their V3.0 revision to stop touch failing at power-on.
void reset_panel_and_touch() {
  pca_write(ioex::REG_CONFIG, 0xFF);  // everything an input until we choose otherwise
  pca_set_mode(ioex::PIN_RESET, false);
  pca_set_mode(ioex::PIN_TOUCH_INT, false);
  pca_set_state(ioex::PIN_RESET, false);
  pca_set_state(ioex::PIN_TOUCH_INT, false);
  delay(20);
  pca_set_state(ioex::PIN_RESET, true);
  delay(100);
  pca_set_mode(ioex::PIN_TOUCH_INT, true);  // hand the line back to the controller
}

// Logs every address that answers. A zero-length transaction becomes i2c_master_probe(),
// which reports a missing device quietly, so this does not flood the log the way a
// register read does. Worth keeping: on IDF 5 a NACK surfaces as ESP_ERR_INVALID_STATE
// (259), which reads like a driver fault rather than "nothing is there", and the first
// bring-up session was spent chasing that. This line says what is actually on the bus.
void scan_i2c() {
  char found[64] = {0};
  int n = 0, len = 0;
  for (uint8_t a = 0x08; a < 0x78; ++a) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      ++n;
      if (len < (int)sizeof(found) - 6) len += snprintf(found + len, sizeof(found) - len, " 0x%02X", a);
    }
  }
  // Serial, not log_i: the build runs at CORE_DEBUG_LEVEL=2 (warn), and this one
  // line at boot is worth printing without turning warn-level logging on.
  if (n) Serial.printf("i2c: %d device(s) answered:%s\n", n, found);
  else Serial.printf("i2c: NOTHING on the bus (SDA %d, SCL %d)\n", pins::I2C_SDA, pins::I2C_SCL);
}

void touch_read_cb(lv_indev_drv_t*, lv_indev_data_t* data) { gt911::poll(data, flipped); }

// ---------------------------------------------------------------- LCD
bool lcd_init() {
  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src = LCD_CLK_SRC_DEFAULT;
  cfg.timings.pclk_hz = lcd::PCLK_HZ;
  cfg.timings.h_res = lcd::W;
  cfg.timings.v_res = lcd::H;
  cfg.timings.hsync_pulse_width = lcd::HSYNC_PULSE;
  cfg.timings.hsync_back_porch = lcd::HSYNC_BACK;
  cfg.timings.hsync_front_porch = lcd::HSYNC_FRONT;
  cfg.timings.vsync_pulse_width = lcd::VSYNC_PULSE;
  cfg.timings.vsync_back_porch = lcd::VSYNC_BACK;
  cfg.timings.vsync_front_porch = lcd::VSYNC_FRONT;
  cfg.timings.flags.pclk_active_neg = 1;  // Elecrow clock the data out on the falling edge
  cfg.data_width = 16;
  cfg.bits_per_pixel = 16;
  cfg.num_fbs = 1;
  cfg.bounce_buffer_size_px = lcd::W * 10;
  cfg.dma_burst_size = 64;
  cfg.hsync_gpio_num = pins::LCD_HSYNC;
  cfg.vsync_gpio_num = pins::LCD_VSYNC;
  cfg.de_gpio_num = pins::LCD_DE;
  cfg.pclk_gpio_num = pins::LCD_PCLK;
  cfg.disp_gpio_num = -1;
  for (int i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = pins::LCD_DATA[i];
  cfg.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&cfg, &panel) != ESP_OK) return false;
  if (esp_lcd_panel_reset(panel) != ESP_OK) return false;
  return esp_lcd_panel_init(panel) == ESP_OK;
}

void flush_cb(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* px) {
  // RGB panels copy into the frame buffer synchronously.
  if (flipped) {
    // A 180 degree turn of a rectangular block is just the pixels in reverse order,
    // because its rows are contiguous. Doing it here rather than through
    // esp_lcd_panel_mirror() keeps it working whether or not the RGB driver supports
    // mirroring, which it does not advertise.
    const int n = (a->x2 - a->x1 + 1) * (a->y2 - a->y1 + 1);
    for (int i = 0, j = n - 1; i < j; ++i, --j) {
      lv_color_t t = px[i];
      px[i] = px[j];
      px[j] = t;
    }
    esp_lcd_panel_draw_bitmap(panel, lcd::W - 1 - a->x2, lcd::H - 1 - a->y2,
                              lcd::W - a->x1, lcd::H - a->y1, px);
  } else {
    esp_lcd_panel_draw_bitmap(panel, a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
  }
  lv_disp_flush_ready(drv);
}

}  // namespace

bool begin() {
  Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);
  Wire.setTimeOut(50);

  reset_panel_and_touch();
  scan_i2c();

  if (!lcd_init()) {
    log_e("LCD init failed");
    return false;
  }

  // Backlight is a plain GPIO here, and not inverted: 100 % duty is full brightness.
  ledcAttach(pins::LCD_BACKLIGHT, 22000, 8);
  set_backlight(100);

  lv_init();
  lv_mutex = xSemaphoreCreateRecursiveMutex();

  const size_t buf_px = (size_t)lcd::W * 100;
  auto* buf = (lv_color_t*)heap_caps_malloc(buf_px * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  if (!buf) {
    log_e("No PSRAM for LVGL buffer");
    return false;
  }
  lv_disp_draw_buf_init(&draw_buf, buf, nullptr, buf_px);
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = lcd::W;
  disp_drv.ver_res = lcd::H;
  disp_drv.flush_cb = flush_cb;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = touch_read_cb;
  lv_indev_drv_register(&indev_drv);
  return true;
}

void set_backlight(uint8_t percent) {
  if (percent > 100) percent = 100;
  if (percent < 3) percent = 3;  // never fully off: the buttons must stay visible
  bl_percent = percent;
  ledcWrite(pins::LCD_BACKLIGHT, (uint32_t)percent * 255 / 100);
}

uint8_t backlight() { return bl_percent; }

void set_flipped(bool on) {
  if (on == flipped) return;
  flipped = on;
  lv_obj_invalidate(lv_scr_act());  // nothing cached is valid any more
}

bool mount_sd() {
  if (sd_ok) return true;
  sd_spi.begin(pins::SD_SCK, pins::SD_MISO, pins::SD_MOSI, pins::SD_CS);
  // 20 MHz is conservative for the ribbon this slot sits on, and the logs are a few
  // hundred bytes a minute, so there is nothing to gain from pushing it.
  sd_ok = SD.begin(pins::SD_CS, sd_spi, 20000000);
  if (!sd_ok) sd_spi.end();
  return sd_ok;
}

fs::FS* sd_fs() { return sd_ok ? &SD : nullptr; }

uint64_t sd_total_bytes() { return sd_ok ? SD.totalBytes() : 0; }
uint64_t sd_used_bytes() { return sd_ok ? SD.usedBytes() : 0; }

bool lvgl_lock(uint32_t timeout_ms) {
  return lv_mutex && xSemaphoreTakeRecursive(lv_mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void lvgl_unlock() { xSemaphoreGiveRecursive(lv_mutex); }

void lvgl_tick() {
  if (lvgl_lock(50)) {
    lv_timer_handler();
    lvgl_unlock();
  }
}

const uint16_t* frame_buffer() {
  if (!panel) return nullptr;
  void* fb = nullptr;
  if (esp_lcd_rgb_panel_get_frame_buffer(panel, 1, &fb) != ESP_OK) return nullptr;
  return (const uint16_t*)fb;
}

uint32_t touches_accepted() { return gt911::accepted(); }
uint32_t touches_filtered() { return gt911::filtered(); }

}  // namespace board

#endif  // BOARD_CROWPANEL_7
