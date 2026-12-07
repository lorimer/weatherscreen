// Host-only stand-ins for the hardware and network modules, with sample data that
// matches the approved mockup.
#include <time.h>
#include <chrono>
#include "WiFi.h"
#include "../../src/board.h"
#include "../../src/history.h"
#include "../../src/net.h"
#include "../../src/sensor.h"
#include "../../src/settings.h"
#include "../../src/storage.h"
#include "../../src/weather.h"

WiFiStub WiFi;
EspStub ESP;
extern "C" uint32_t millis() {
  using namespace std::chrono;
  static auto t0 = steady_clock::now();
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

namespace board {
void set_backlight(uint8_t) {}
uint8_t backlight() { return 100; }
// The renderer draws straight into a buffer, so there is no panel to flip and no card
// to mount. These exist only to satisfy the linker.
void set_flipped(bool) {}
bool mount_sd() { return false; }
uint64_t sd_total_bytes() { return 0; }
uint64_t sd_used_bytes() { return 0; }
uint32_t touches_accepted() { return 0; }
uint32_t touches_filtered() { return 0; }
}
namespace net {
bool connected() { return true; }
String ip() { return "192.168.1.50"; }
int rssi() { return -52; }
bool ap_active() { return false; }
String ap_name() { return "oldmanweather-a1b2"; }
void set_setup_active(bool) {}
void request_weather() {}
void request_reconnect() {}
bool weather_ok() { return true; }
String last_weather_error() { return ""; }
}
namespace sensor { const char* chip_name() { return "BME280"; } }
namespace storage {
const char* medium() { return "microSD"; }
uint64_t total_bytes() { return 15500ull << 20; }
uint64_t used_bytes() { return 2ull << 20; }
}
namespace settings {
Settings s;
Settings& get() { return s; }
void save() {}
String hostname() { return "oldmanweather-a1b2"; }
}
namespace history {
int taps_added = 0;
void add_tap(int) { ++taps_added; }
size_t tap_count() { return 214; }
bool snapshot_if_newer(uint32_t have, Snapshot* out) {
  if (have == 7) return false;
  Snapshot s;
  s.version = 7;
  s.wx_valid = true;
  auto& w = s.wx;
  w.valid = true; w.fetched = time(nullptr);
  // The worst case for the layout, not a comfortable one. A mild mock (72 deg, "Sunny")
  // is what let the current-conditions row overflow unnoticed when the weather pane
  // narrowed: every string here is the longest the real device can produce.
  w.temp_f = 105; w.feels_f = 105; w.wind_mph = 25; w.code = 56; w.is_day = true;
  w.today.hi = 105; w.today.lo = 72;
  int64_t mid = (time(nullptr) / 86400) * 86400;
  // Worst-case forecast temperatures too: three digits against a negative two-digit low
  // is the widest the high/low row can get.
  int codes[3] = {0, 2, 61}, hi[3] = {105, 68, 60}, lo[3] = {-25, 45, 41}, pp[3] = {5, 20, 70};
  for (int k = 0; k < 3; ++k) { w.next[k].date = mid + 86400LL * (k + 1); w.next[k].code = codes[k]; w.next[k].hi = hi[k]; w.next[k].lo = lo[k]; w.next[k].precip_pct = pp[k]; }
  // Barometric outlook: one of each arrow, and the widest value string the line can hold.
  float fcp[3] = {30.12f, 29.81f, 29.96f};
  Trend fct[3] = {Trend::Falling, Trend::Rising, Trend::Steady};
  for (int k = 0; k < 3; ++k) { s.fc_pressure_inhg[k] = fcp[k]; s.fc_trend[k] = fct[k]; }
  // Offset the clock onto Wednesday, September 30 at 12:45 PM: the longest weekday, the
  // longest month name and the widest time string the header will ever have to hold.
  struct tm want = {};
  want.tm_year = 2026 - 1900; want.tm_mon = 8; want.tm_mday = 30;
  want.tm_hour = 12; want.tm_min = 45;
  s.utc_offset_s = (int32_t)(timegm(&want) - time(nullptr));
  s.pressure_inhg = 29.84f;
  s.trend = Trend::Falling;
  for (int i = 0; i < SERIES_POINTS; ++i) {
    float x = i / float(SERIES_POINTS - 1);
    s.pressure_series[i] = x < 0.45f ? 30.04f + 0.02f * sinf(i * 0.4f) : 30.04f - (x - 0.45f) * 0.36f;
    s.pain_series[i] = (i > 27 && i < 42) ? NAN : 2.0f + 2.3f * powf(x, 1.6f);
  }
  *out = s;
  return true;
}
}
namespace weather {
const char* describe(int c, bool day) {
  switch (c) {
    case 0: return day ? "Sunny" : "Clear";
    case 2: return "Partly cloudy";
    case 56: return "Freezing drizzle";   // the longest condition weather.cpp can return
    case 61: return "Rain";
    default: return "Cloudy";
  }
}
const char* describe_forecast(int c, int pp) {
  if (c == 61) return pp >= 60 ? "Rain likely" : "Chance of rain";
  return describe(c, true);
}
bool geocode(const String&, std::vector<Place>*, String*) { return false; }
}
