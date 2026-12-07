// Board layer for the Waveshare ESP32-S3-Touch-LCD-7B (1024x600). This was the original
// target; the product board is now the Elecrow CrowPanel 7.0" in board_crowpanel.cpp.
// Kept building, and selected by env:waveshare, in case a 7B turns up later.
#ifdef BOARD_WAVESHARE_7B

#include "board.h"

#include <Arduino.h>
#include <SD_MMC.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <lvgl.h>

#include "config.h"
#include "gt911.h"

namespace board {
namespace {

esp_lcd_panel_handle_t panel = nullptr;
SemaphoreHandle_t lv_mutex = nullptr;
uint8_t ioex_out = 0xFF;
uint8_t bl_percent = 100;
bool flipped = false;
bool sd_ok = false;

lv_disp_draw_buf_t draw_buf;
lv_disp_drv_t disp_drv;
lv_indev_drv_t indev_drv;

// ---------------------------------------------------------------- IO expander
bool ioex_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ioex::ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

void ioex_pin(uint8_t pin, bool high) {
  if (high) ioex_out |= (1 << pin);
  else ioex_out &= ~(1 << pin);
  ioex_write(ioex::REG_OUT, ioex_out);
}

// ---------------------------------------------------------------- GT911 touch
// Reset with INT held low selects I2C address 0x5D (same sequence as Waveshare's
// driver). Everything after reset is shared with the other board, in gt911.cpp.
void touch_reset() {
  pinMode(pins::TOUCH_INT, OUTPUT);
  ioex_pin(ioex::PIN_TOUCH_RST, false);
  delay(100);
  digitalWrite(pins::TOUCH_INT, LOW);
  delay(100);
  ioex_pin(ioex::PIN_TOUCH_RST, true);
  delay(200);
  pinMode(pins::TOUCH_INT, INPUT);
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
  cfg.timings.flags.pclk_active_neg = 1;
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

  // All expander pins as outputs; USB (not CAN) on the shared port; backlight on.
  ioex_write(ioex::REG_MODE, 0xFF);
  ioex_out = 0xFF & ~(1 << ioex::PIN_USB_CAN_SEL);
  ioex_write(ioex::REG_OUT, ioex_out);

  touch_reset();

  if (!lcd_init()) {
    log_e("LCD init failed");
    return false;
  }
  ioex_pin(ioex::PIN_BACKLIGHT, true);
  set_backlight(100);

  lv_init();
  lv_mutex = xSemaphoreCreateRecursiveMutex();

  const size_t buf_px = lcd::W * 100;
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
  // The expander's PWM is inverted: 0 = full brightness. Waveshare caps it at 97.
  uint8_t duty = 100 - percent;
  if (duty > 97) duty = 97;
  ioex_write(ioex::REG_PWM, (uint8_t)(duty * 255 / 100));
}

uint8_t backlight() { return bl_percent; }

void set_flipped(bool on) {
  if (on == flipped) return;
  flipped = on;
  lv_obj_invalidate(lv_scr_act());  // nothing cached is valid any more
}

bool mount_sd() {
  if (sd_ok) return true;
  ioex_pin(ioex::PIN_SD_CS, true);  // the slot shares pins; raise CS before driving them
  sd_ok = SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0) &&
          SD_MMC.begin("/sdcard", /*mode1bit=*/true, /*format_if_mount_failed=*/false);
  return sd_ok;
}

fs::FS* sd_fs() { return sd_ok ? &SD_MMC : nullptr; }

uint64_t sd_total_bytes() { return sd_ok ? SD_MMC.totalBytes() : 0; }
uint64_t sd_used_bytes() { return sd_ok ? SD_MMC.usedBytes() : 0; }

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

#endif  // BOARD_WAVESHARE_7B
