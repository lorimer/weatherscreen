#include "gt911.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace gt911 {
namespace {

constexpr uint16_t REG_POINT_INFO = 0x814E;
constexpr uint16_t REG_FIRST_POINT = 0x814F;

bool read_regs(uint16_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(GT911_ADDR);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)GT911_ADDR, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; ++i) buf[i] = Wire.read();
  return true;
}

// The controller holds its sample until the status byte is cleared.
void clear_status() {
  Wire.beginTransmission(GT911_ADDR);
  Wire.write(REG_POINT_INFO >> 8);
  Wire.write(REG_POINT_INFO & 0xFF);
  Wire.write(0x00);
  Wire.endTransmission();
}

struct {
  bool reported = false;   // currently reporting "pressed" to LVGL
  bool multi = false;      // multi-touch seen during this contact
  uint32_t start = 0;      // when the current single contact began
  uint32_t last_data = 0;  // last time the controller had fresh data
  int npts = 0;
  uint16_t x = 0, y = 0;
  uint32_t accepted = 0, filtered = 0;
} tch;

}  // namespace

void poll(lv_indev_data_t* data, bool flipped) {
  const uint32_t now = millis();
  uint8_t status = 0;
  if (read_regs(REG_POINT_INFO, &status, 1) && (status & 0x80)) {
    int n = status & 0x0F;
    if (n > 5) n = 0;
    if (n >= 1) {
      uint8_t p[8];
      if (read_regs(REG_FIRST_POINT, p, 8)) {
        tch.x = (uint16_t)p[1] | ((uint16_t)p[2] << 8);
        tch.y = (uint16_t)p[3] | ((uint16_t)p[4] << 8);
      }
    }
    clear_status();
    tch.npts = n;
    tch.last_data = now;
  } else if (now - tch.last_data > 120) {
    tch.npts = 0;  // controller stopped reporting: treat as released
  }

  if (tch.npts == 0) {
    if (tch.start && !tch.reported && !tch.multi) tch.filtered++;  // too short
    tch.reported = false;
    tch.multi = false;
    tch.start = 0;
  } else if (tch.npts >= 2 || tch.multi) {
    if (!tch.multi) tch.filtered++;
    tch.multi = true;
    tch.reported = false;
  } else {
    if (!tch.start) tch.start = now;
    if (!tch.reported && now - tch.start >= timing::TOUCH_MIN_MS) {
      tch.reported = true;
      tch.accepted++;
    }
  }

  uint16_t px = tch.x < lcd::W ? tch.x : lcd::W - 1;
  uint16_t py = tch.y < lcd::H ? tch.y : lcd::H - 1;
  if (flipped) {
    px = lcd::W - 1 - px;
    py = lcd::H - 1 - py;
  }
  data->point.x = px;
  data->point.y = py;
  data->state = tch.reported ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

uint32_t accepted() { return tch.accepted; }
uint32_t filtered() { return tch.filtered; }

}  // namespace gt911
