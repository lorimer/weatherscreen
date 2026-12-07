#include "gt911.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace gt911 {
namespace {

constexpr uint16_t REG_POINT_INFO = 0x814E;
constexpr uint16_t REG_FIRST_POINT = 0x814F;

// A controller that does not answer must not be polled at the LVGL input rate. An
// unseated touch flex cable on the bench produced two error lines every 23 ms -- 80 a
// second, for ever -- which buries every other message in the log and burns the UART.
// After a few consecutive failures, retry once a second and say so exactly once.
// (On IDF 5 a plain NACK arrives as ESP_ERR_INVALID_STATE, logged by the Arduino HAL at
// error level, so there is no way to silence it other than not making the call.)
struct {
  uint16_t fails = 0;
  uint32_t next_try = 0;
  bool announced = false;
} absent;
constexpr uint16_t ABSENT_AFTER = 8;
constexpr uint32_t ABSENT_RETRY_MS = 1000;

bool read_regs(uint16_t reg, uint8_t* buf, size_t n) {
  if (absent.fails >= ABSENT_AFTER) {
    const uint32_t now = millis();
    if ((int32_t)(now - absent.next_try) < 0) return false;
    absent.next_try = now + ABSENT_RETRY_MS;
  }
  Wire.beginTransmission(GT911_ADDR);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((int)GT911_ADDR, (int)n) != (int)n) {
    if (absent.fails < ABSENT_AFTER) ++absent.fails;
    if (absent.fails >= ABSENT_AFTER && !absent.announced) {
      absent.announced = true;
      log_e("gt911: no answer at 0x%02X -- touch is dead; check the flex cable", GT911_ADDR);
    }
    return false;
  }
  for (size_t i = 0; i < n; ++i) buf[i] = Wire.read();
  if (absent.fails) {  // it came back
    absent.fails = 0;
    if (absent.announced) { absent.announced = false; log_w("gt911: touch is answering again"); }
  }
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
