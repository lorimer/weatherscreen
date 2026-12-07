#include "web.h"

#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>

#include <vector>

#include "board.h"
#include "config.h"
#include "events.h"
#include "history.h"
#include "assets.h"
#include "favicon.h"
#include "net.h"
#include "sensor.h"
#include "settings.h"
#include "storage.h"
#include "ui.h"
#include "weather.h"
#include "web_page.h"

namespace web {
namespace {

WebServer server(80);
bool started = false;
bool upload_ok = false;
bool upload_authed = false;
String upload_err;

bool auth() {
  const auto& p = settings::get().admin_pass;
  if (p.length() >= 8 && server.authenticate("admin", p.c_str())) return true;
  // A browser's first request carries no credentials, and that 401 is how it learns to
  // ask -- logging those would bury the log in ordinary page loads. A request that
  // carries a wrong password is the one worth recording, and it is rate-limited because
  // a script can produce thousands.
  if (server.hasHeader("Authorization")) {
    static uint32_t last = 0, since_last = 0;
    const uint32_t now = millis();
    ++since_last;
    if (!last || now - last > 60000) {
      events::log(events::Kind::Auth, false, "%u bad password%s from %s",
                  (unsigned)since_last, since_last == 1 ? "" : "s",
                  server.client().remoteIP().toString().c_str());
      last = now ? now : 1;
      since_last = 0;
    }
  }
  server.requestAuthentication(BASIC_AUTH, "Old Man Weather");
  return false;
}

String esc(const String& s) {
  String o;
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

String jnum(float v, int d) { return isnan(v) ? String("null") : String(v, d); }

void send_json(const String& j) { server.send(200, "application/json", j); }

void h_index() {
  if (!auth()) return;
  // This line is the authentication record, which is why it survived being cut: the page
  // is the only route a person opens directly, and reaching it means a correct password
  // was sent. It is one line per visit, not per request -- everything else on the page is
  // fetched by the page itself. See docs/decisions.md D-019.
  events::log(events::Kind::Auth, true, "page opened from %s",
              server.client().remoteIP().toString().c_str());
  server.send_P(200, "text/html", WEB_PAGE);
}

// Deliberately not behind auth(): the browser asks for this before it has credentials,
// and a 401 here makes some browsers re-prompt on every page load. It is a logo, so
// there is nothing to protect. Cached for a year since only an OTA can change it.
void h_favicon() {
  server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server.send_P(200, "image/x-icon", (const char*)FAVICON_ICO, FAVICON_ICO_LEN);
}

void h_status() {
  if (!auth()) return;
  const auto& s = settings::get();
  String h = history::status_json();  // {...}
  h.remove(h.length() - 1);           // drop closing brace to append device fields
  char storage_s[80];
  snprintf(storage_s, sizeof storage_s, "%s, %llu of %llu MB used", storage::medium(),
           (unsigned long long)(storage::used_bytes() >> 20), (unsigned long long)(storage::total_bytes() >> 20));
  h += ",\"device_name\":\"" + esc(s.device_name) + "\"";
  h += ",\"hostname\":\"" + settings::hostname() + "\"";
  h += ",\"place\":\"" + esc(s.place) + "\"";
  h += ",\"firmware\":\"" FW_VERSION "\"";
  h += ",\"build\":\"" FW_BUILD "\"";
  h += ",\"uptime_s\":" + String(millis() / 1000);
  h += ",\"ip\":\"" + net::ip() + "\"";
  h += ",\"wifi\":\"" + esc(net::connected() ? s.ssid + " (" + String(net::rssi()) + " dBm)" : String("offline")) +
       (net::ap_active() ? ", hotspot on" : "") + "\"";
  h += ",\"weather_ok\":" + String(net::weather_ok() ? "true" : "false");
  h += ",\"weather_error\":\"" + esc(net::last_weather_error()) + "\"";
  h += ",\"sensor\":\"" + String(sensor::chip_name()) + "\"";
  h += ",\"storage\":\"" + String(storage_s) + "\"";
  // The screen is blank-with-a-message when this is not "ok", and the maintainer is
  // usually not in the house, so it has to be visible from here.
  h += ",\"assets\":\"" + esc(assets::ready() ? String("ok, ") + String(assets::bytes_loaded() / 1024) + " KB from the card"
                                                 : String(assets::error())) + "\"";
  h += ",\"backlight\":" + String(board::backlight());
  h += ",\"touch_ok\":" + String(board::touches_accepted());
  h += ",\"touch_filtered\":" + String(board::touches_filtered());
  h += ",\"health_every_s\":" + String(timing::HEALTH_EVERY_S);
  h += ",\"events\":\"" + String(events::logged()) + " logged, " + String(events::dropped()) +
       " dropped, " + String(storage::diag_bytes() / 1024) + " KB on " + storage::medium() + "\"";
  h += ",\"heap\":" + String(ESP.getFreeHeap());
  h += ",\"psram\":" + String(ESP.getFreePsram());
  h += "}";
  send_json(h);
}

// ?from=&to= (unix seconds) or ?hours=N ending now.
void range_args(int64_t* from, int64_t* to) {
  *to = server.hasArg("to") ? atoll(server.arg("to").c_str()) : 0;
  *from = server.hasArg("from") ? atoll(server.arg("from").c_str()) : 0;
  if (!*from && server.hasArg("hours")) *from = (int64_t)time(nullptr) - (int64_t)server.arg("hours").toInt() * 3600;
}

void h_range() {
  if (!auth()) return;
  send_json(history::range_json());
}

void h_series() {
  if (!auth()) return;
  int64_t f, t;
  range_args(&f, &t);
  send_json(history::series_json(f, t));
}

void h_daily() {
  if (!auth()) return;
  int64_t f, t;
  range_args(&f, &t);
  send_json(history::daily_json(f, t));
}

void h_profile() {
  if (!auth()) return;
  int64_t f, t;
  range_args(&f, &t);
  send_json(history::profile_json(f, t));
}

void h_correlation() {
  if (!auth()) return;
  int64_t f, t;
  range_args(&f, &t);
  send_json(history::correlation_json(f, t));
}

void h_settings_get() {
  if (!auth()) return;
  const auto& s = settings::get();
  String j = "{";
  j += "\"device_name\":\"" + esc(s.device_name) + "\"";
  j += ",\"place\":\"" + esc(s.place) + "\"";
  j += ",\"lat\":" + jnum(s.lat, 4) + ",\"lon\":" + jnum(s.lon, 4) + ",\"elevation_m\":" + jnum(s.elevation_m, 0);
  j += ",\"ssid\":\"" + esc(s.ssid) + "\"";
  j += ",\"day_brightness\":" + String(s.day_brightness);
  j += ",\"night_brightness\":" + String(s.night_brightness);
  j += ",\"fade_minutes\":" + String(s.fade_minutes);
  j += ",\"bandwidth_h\":" + String(s.pain.bandwidth_h, 2);
  j += ",\"gap_h\":" + String(s.pain.gap_h, 2);
  j += ",\"density_window_h\":" + String(s.pain.density_window_h, 2);
  j += ",\"support_full\":" + String(s.pain.support_full, 2);
  j += ",\"cutoff_floor\":" + String(s.pain.cutoff_floor, 2);
  j += "}";
  send_json(j);
}

void h_settings_post() {
  if (!auth()) return;
  auto& s = settings::get();
  bool wifi = false, loc = false, pass = false;
  auto has = [](const char* k) { return server.hasArg(k) && server.arg(k).length() > 0; };
  auto clampf = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; };
  if (has("device_name")) { s.device_name = server.arg("device_name"); pass = true; }
  if (has("lat") && has("lon")) {
    s.lat = server.arg("lat").toFloat();
    s.lon = server.arg("lon").toFloat();
    s.place = server.arg("place");
    s.elevation_m = has("elevation_m") ? server.arg("elevation_m").toFloat() : NAN;
    loc = true;
  }
  if (has("ssid")) { if (server.arg("ssid") != s.ssid) wifi = true; s.ssid = server.arg("ssid"); }
  if (has("wifi_pass")) { s.wifi_pass = server.arg("wifi_pass"); wifi = true; }
  if (has("admin_pass")) {
    if (server.arg("admin_pass").length() < 8) {
      server.send(400, "text/plain", "Password must be at least 8 characters");
      return;
    }
    s.admin_pass = server.arg("admin_pass");
    pass = true;
  }
  if (has("day_brightness")) s.day_brightness = constrain(server.arg("day_brightness").toInt(), 10, 100);
  if (has("night_brightness")) s.night_brightness = constrain(server.arg("night_brightness").toInt(), 3, 100);
  if (has("fade_minutes")) s.fade_minutes = constrain(server.arg("fade_minutes").toInt(), 0, 180);
  if (has("bandwidth_h")) s.pain.bandwidth_h = clampf(server.arg("bandwidth_h").toFloat(), 2, 72);
  if (has("gap_h")) s.pain.gap_h = clampf(server.arg("gap_h").toFloat(), 4, 96);
  if (has("density_window_h")) s.pain.density_window_h = clampf(server.arg("density_window_h").toFloat(), 0.1f, 12);
  if (has("support_full")) s.pain.support_full = clampf(server.arg("support_full").toFloat(), 1, 20);
  if (has("cutoff_floor")) s.pain.cutoff_floor = clampf(server.arg("cutoff_floor").toFloat(), 1, 4);
  if (s.pain.gap_h < s.pain.bandwidth_h) s.pain.gap_h = s.pain.bandwidth_h;
  settings::save();
  server.send(200, "text/plain", "OK");
  if (loc) net::request_weather();
  if (wifi || pass) net::request_reconnect();  // also restarts mDNS/OTA with new name/password
  history::recompute();
}

void h_geocode() {
  if (!auth()) return;
  std::vector<weather::Place> res;
  String err;
  weather::geocode(server.arg("q"), &res, &err);
  String j = "[";
  for (size_t i = 0; i < res.size(); ++i) {
    if (i) j += ',';
    j += "{\"name\":\"" + esc(res[i].name) + "\",\"region\":\"" + esc(res[i].region) + "\",\"lat\":" +
         String(res[i].lat, 4) + ",\"lon\":" + String(res[i].lon, 4) + ",\"elevation\":" + jnum(res[i].elevation, 0) + "}";
  }
  send_json(j + "]");
}

void stream_file(const char* path, const char* name) {
  if (!auth()) return;
  File f = storage::fs().open(path, FILE_READ);
  if (!f) {
    server.send(404, "text/plain", "No data yet");
    return;
  }
  server.sendHeader("Content-Disposition", String("attachment; filename=") + name);
  server.streamFile(f, "text/csv");
  f.close();
}

class StringPrint : public Print {
 public:
  String s;
  size_t write(uint8_t c) override { s += (char)c; return 1; }
};

void h_daily_csv() {
  if (!auth()) return;
  int64_t f, t;
  range_args(&f, &t);
  if (!f) f = 1;  // whole history by default
  StringPrint p;
  history::write_daily_csv(p, f, t);
  server.sendHeader("Content-Disposition", "attachment; filename=daily.csv");
  server.send(200, "text/csv", p.s);
}

// The log view. Built in one String rather than streamed, because streaming would hold
// the storage mutex across the network write and a pain tap on the other core writes
// through that same mutex. 200 rows is about 20 kB of heap for a moment.
void h_events() {
  if (!auth()) return;
  int n = server.hasArg("n") ? server.arg("n").toInt() : 200;
  if (n < 1 || n > 500) n = 200;
  if (!storage::ready()) {   // no card: the ring is all there is
    send_json(events::recent_json(n));
    return;
  }
  String j = "[";
  bool first = true;
  storage::read_events(n, [&](int64_t t, const char* kind, bool ok, const char* msg) {
    if (!first) j += ',';
    first = false;
    j += "{\"t\":" + String((long long)t) + ",\"kind\":\"" + esc(kind) +
         "\",\"ok\":" + (ok ? "true" : "false") + ",\"msg\":\"" + esc(msg) + "\"}";
  });
  send_json(j + "]");
}

// Health, bucketed server-side. The point of bucketing here rather than in the page is
// that every row is still read: a reboot is an *uptime going backwards*, which survives
// bucketing but would not survive sending every nth row. Downtime is the absence of
// heartbeats, so a bucket's row count against how many it could hold is the "was it
// booted" trace -- there is no supply-rail hardware to measure (events.h).
void h_health() {
  if (!auth()) return;
  constexpr int NB = 240;
  static struct B {
    uint16_t n, wifi, reboots;
    int32_t rssi_sum;
    uint32_t heap_min, psram_min;
  } b[NB];
  memset(b, 0, sizeof b);

  int64_t to = server.hasArg("to") ? atoll(server.arg("to").c_str()) : (int64_t)time(nullptr);
  int64_t hours = server.hasArg("hours") ? atoll(server.arg("hours").c_str()) : 48;
  if (hours < 1) hours = 1;
  if (hours > 24 * 400) hours = 24 * 400;
  int64_t from = server.hasArg("from") ? atoll(server.arg("from").c_str()) : to - hours * 3600;
  if (to <= from) to = from + 3600;
  const int64_t span = to - from;

  int64_t prev_up = -1;
  uint32_t rows = 0;
  storage::read_health([&](int64_t t, int rssi, bool wifi, uint32_t heap, uint32_t psram,
                           uint32_t up) {
    // Uptime is checked across every row, in file order, including rows outside the
    // window -- otherwise a reboot at the edge of the window is invisible.
    const bool rebooted = prev_up >= 0 && (int64_t)up < prev_up;
    prev_up = up;
    if (t < from || t >= to) return;
    int i = (int)((t - from) * NB / span);
    if (i < 0 || i >= NB) return;
    B& k = b[i];
    if (!k.n) { k.heap_min = heap; k.psram_min = psram; }
    ++k.n;
    ++rows;
    // RSSI is only summed for rows that were online. net::rssi() returns 0 when it is
    // not, and 0 dBm is a perfect signal -- averaged in, an outage would draw as a spike
    // to the top of the chart.
    if (wifi) { ++k.wifi; k.rssi_sum += rssi; }
    if (heap < k.heap_min) k.heap_min = heap;
    if (psram < k.psram_min) k.psram_min = psram;
    if (rebooted) ++k.reboots;
  });

  String j = "{\"from\":" + String((long long)from) + ",\"to\":" + String((long long)to);
  j += ",\"bucket_s\":" + String((long)(span / NB));
  j += ",\"every_s\":" + String(timing::HEALTH_EVERY_S);
  j += ",\"rows\":" + String(rows) + ",\"b\":[";
  for (int i = 0; i < NB; ++i) {
    if (i) j += ',';
    if (!b[i].n) { j += "0"; continue; }   // a bare 0 is "no heartbeat in this bucket"
    j += "[" + String(b[i].n) + "," + String(b[i].wifi) + "," +
         String(b[i].wifi ? b[i].rssi_sum / (int)b[i].wifi : 0) + "," +
         String(b[i].heap_min) + "," +
         String(b[i].psram_min) + "," + String(b[i].reboots) + "]";
  }
  send_json(j + "]}");
}

// ---- the Screen view --------------------------------------------------------------
// A 24-bit BMP of the panel's frame buffer: what is physically on the glass, for remote
// administration. BMP because it needs no encoder -- there is no JPEG hardware on the
// ESP32-S3 and no encoder in the Arduino core, and a PNG without compression would be
// larger than this. Sizes: 1.1 MB full, 288 kB at half, 72 kB at quarter, so half is the
// default and the page says what each one costs.
void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

void h_screen() {
  if (!auth()) return;
  const uint16_t* fb = board::frame_buffer();
  if (!fb) {
    server.send(503, "text/plain", "This board cannot read its frame buffer back");
    return;
  }
  int sc = server.hasArg("scale") ? server.arg("scale").toInt() : 2;
  if (sc != 1 && sc != 2 && sc != 4) sc = 2;
  const int w = lcd::W / sc, h = lcd::H / sc;
  const size_t stride = (size_t)w * 3;
  // A BMP row is padded to 4 bytes. At 24 bpp that needs the width in pixels to be a
  // multiple of 4, at every accepted scale, which is what these assert. 800 -> 800, 400,
  // 200 and 1024 -> 1024, 512, 256 all qualify, so no row ever needs padding and the
  // content length below is exact.
  static_assert(lcd::W % 16 == 0, "a BMP row would need padding at scale 4");
  static_assert(lcd::H % 4 == 0, "scale 4 would drop part of the last row");

  // A copy, taken under the LVGL lock, rather than streaming straight out of the frame
  // buffer: the transfer takes seconds on a slow link and the screen would redraw
  // underneath it, giving a picture that was never on the glass.
  const size_t npx = (size_t)lcd::W * lcd::H;
  auto* snap = (uint16_t*)heap_caps_malloc(npx * 2, MALLOC_CAP_SPIRAM);
  if (!snap) {
    server.send(503, "text/plain", "Out of memory for a screen snapshot");
    return;
  }
  const bool locked = board::lvgl_lock(2000);
  memcpy(snap, fb, npx * 2);
  if (locked) board::lvgl_unlock();

  uint8_t hdr[54] = {};
  const uint32_t img = (uint32_t)(stride * h);
  hdr[0] = 'B'; hdr[1] = 'M';
  put32(hdr + 2, 54 + img);
  put32(hdr + 10, 54);
  put32(hdr + 14, 40);
  put32(hdr + 18, (uint32_t)w);
  put32(hdr + 22, (uint32_t)h);     // positive: rows are stored bottom-up
  hdr[26] = 1;                      // planes
  hdr[28] = 24;                     // bits per pixel
  put32(hdr + 34, img);
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(54 + img);
  server.send(200, "image/bmp", "");
  server.sendContent((const char*)hdr, sizeof hdr);

  constexpr int BATCH = 8;
  std::vector<uint8_t> out(stride * BATCH);
  for (int y = h - 1; y >= 0; y -= BATCH) {
    // The page replaces the image src to refresh, which cancels the previous load, and
    // on auto-refresh that happens while this is still converting pixels. Without this
    // the net task would finish a megabyte of work for a client that has gone.
    if (!server.client().connected()) break;
    size_t n = 0;
    for (int k = 0; k < BATCH && y - k >= 0; ++k) {
      const int sy = (y - k) * sc;
      for (int x = 0; x < w; ++x) {
        // Box average over the sc x sc source block, so shrinking does not break up
        // anti-aliased text the way picking one pixel would.
        uint32_t r = 0, g = 0, b = 0;
        for (int dy = 0; dy < sc; ++dy) {
          const uint16_t* row = snap + (size_t)(sy + dy) * lcd::W + (size_t)x * sc;
          for (int dx = 0; dx < sc; ++dx) {
            const uint16_t v = row[dx];
            r += (v >> 11) & 0x1F;
            g += (v >> 5) & 0x3F;
            b += v & 0x1F;
          }
        }
        const uint32_t np = (uint32_t)sc * sc;
        out[n++] = (uint8_t)(b * 255 / (31 * np));   // BMP pixels are BGR
        out[n++] = (uint8_t)(g * 255 / (63 * np));
        out[n++] = (uint8_t)(r * 255 / (31 * np));
      }
    }
    server.sendContent((const char*)out.data(), n);
    // A full-size image on a slow link can take tens of seconds, and this runs inside
    // the net task, which the 30 s watchdog is watching.
    esp_task_wdt_reset();
  }
  heap_caps_free(snap);
}

void h_restart() {
  if (!auth()) return;
  events::log(events::Kind::Boot, true, "restart requested from %s",
              server.client().remoteIP().toString().c_str());
  events::flush();   // it is about to reboot; the ring would go with it
  server.send(200, "text/plain", "Restarting");
  delay(500);
  ESP.restart();
}

void h_update_done() {
  if (!upload_authed) {
    auth();
    return;
  }
  if (upload_ok) {
    events::log(events::Kind::Update, true, "installed over %s, restarting", FW_VERSION);
    events::flush();   // the next boot is a different image; this line has to be on the card
    server.send(200, "text/plain", "Installed. Restarting now; the page will be back in about 30 seconds.");
    delay(800);
    ESP.restart();
  } else {
    ui::post_updating(false);
    events::log(events::Kind::Update, false, "upload failed: %s", upload_err.c_str());
    server.send(500, "text/plain", "Update failed: " + upload_err);
  }
}

void h_update_upload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    const auto& p = settings::get().admin_pass;
    upload_authed = p.length() >= 8 && server.authenticate("admin", p.c_str());
    upload_ok = false;
    upload_err = "";
    if (!upload_authed) return;
    ui::post_updating(true);
    events::log(events::Kind::Update, true, "upload started from %s",
                server.client().remoteIP().toString().c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) upload_err = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (upload_authed && upload_err.isEmpty() && Update.write(up.buf, up.currentSize) != up.currentSize)
      upload_err = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (upload_authed && upload_err.isEmpty()) {
      if (Update.end(true)) upload_ok = true;
      else upload_err = Update.errorString();
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    upload_err = "aborted";
  }
}

}  // namespace

void begin() {
  if (started) return;
  server.on("/", HTTP_GET, h_index);
  server.on("/favicon.ico", HTTP_GET, h_favicon);
  server.on("/api/status", HTTP_GET, h_status);
  server.on("/api/series", HTTP_GET, h_series);
  server.on("/api/range", HTTP_GET, h_range);
  server.on("/api/daily", HTTP_GET, h_daily);
  server.on("/api/profile", HTTP_GET, h_profile);
  server.on("/api/correlation", HTTP_GET, h_correlation);
  server.on("/api/settings", HTTP_GET, h_settings_get);
  server.on("/api/settings", HTTP_POST, h_settings_post);
  server.on("/api/geocode", HTTP_GET, h_geocode);
  server.on("/screen.bmp", HTTP_GET, h_screen);
  server.on("/api/events", HTTP_GET, h_events);
  server.on("/api/health", HTTP_GET, h_health);
  server.on("/api/restart", HTTP_POST, h_restart);
  server.on("/export/pain.csv", HTTP_GET, [] { stream_file("/pain.csv", "pain.csv"); });
  server.on("/export/pressure.csv", HTTP_GET, [] { stream_file("/pressure.csv", "pressure.csv"); });
  server.on("/export/daily.csv", HTTP_GET, h_daily_csv);
  server.on("/export/events.csv", HTTP_GET, [] { stream_file("/events.csv", "events.csv"); });
  server.on("/export/health.csv", HTTP_GET, [] { stream_file("/health.csv", "health.csv"); });
  server.on("/update", HTTP_POST, h_update_done, h_update_upload);
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
  server.begin();
  started = true;
}

void handle() {
  if (started) server.handleClient();
}

}  // namespace web
