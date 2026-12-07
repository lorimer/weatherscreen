#include "storage.h"

#include <LittleFS.h>

#include "board.h"
#include "config.h"

namespace storage {
namespace {
bool sd_ok = false;
bool lfs_ok = false;
SemaphoreHandle_t mtx = xSemaphoreCreateMutex();

struct Lock {
  Lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};

bool append_line(const char* path, const char* header, const char* line) {
  if (!sd_ok && !lfs_ok) return false;
  Lock l;
  bool exists = fs().exists(path);
  File f = fs().open(path, FILE_APPEND);
  if (!f) return false;
  if (!exists) f.print(header);
  size_t n = f.print(line);
  f.close();
  return n > 0;
}

// The diagnostic logs are the only files the firmware ever deletes from, so the caps are
// here and nowhere near pain.csv or pressure.csv. On a card these are pocket change; on
// the 128 kB LittleFS fallback there is no room for them at all, so they shrink to a size
// that still leaves the user's own data somewhere to go.
uint32_t cap_for(uint32_t sd_cap, uint32_t flash_cap) { return sd_ok ? sd_cap : flash_cap; }

uint32_t file_bytes(const char* path) {
  if (!sd_ok && !lfs_ok) return 0;
  Lock l;
  File f = fs().open(path, FILE_READ);
  if (!f) return 0;
  uint32_t n = f.size();
  f.close();
  return n;
}

// One generation back is kept, so the live file can be truncated without losing the
// hour before it. Takes no Lock: the callers hold it.
void roll_if_over(const char* path, uint32_t cap) {
  File f = fs().open(path, FILE_READ);
  if (!f) return;
  const uint32_t n = f.size();
  f.close();
  if (n <= cap) return;
  char old_path[40];
  snprintf(old_path, sizeof old_path, "%s.1", path);
  fs().remove(old_path);
  fs().rename(path, old_path);
}

bool append_capped(const char* path, const char* header, const char* line, uint32_t cap) {
  if (!sd_ok && !lfs_ok) return false;
  Lock l;
  roll_if_over(path, cap);
  bool exists = fs().exists(path);
  File f = fs().open(path, FILE_APPEND);
  if (!f) return false;
  if (!exists) f.print(header);
  size_t n = f.print(line);
  f.close();
  return n > 0;
}

void read_lines(const char* path, const std::function<void(char*)>& fn) {
  if (!sd_ok && !lfs_ok) return;
  Lock l;
  File f = fs().open(path, FILE_READ);
  if (!f) return;
  char buf[160];   // an event row is the longest: a 56-char message plus kind and stamp
  while (f.available()) {
    size_t n = f.readBytesUntil('\n', buf, sizeof buf - 1);
    buf[n] = 0;
    if (n && isdigit((unsigned char)buf[0])) fn(buf);  // skips the header
  }
  f.close();
}
}  // namespace

bool begin() {
  // How the slot is wired is the board's business: SDMMC behind an expander on one,
  // plain SPI on another, absent on the bring-up rig.
  if (board::mount_sd()) {
    sd_ok = true;
    log_i("Logging to microSD");
    return true;
  }
  lfs_ok = LittleFS.begin(/*formatOnFail=*/true);
  log_w("No SD card; logging to internal flash: %d", lfs_ok);
  return lfs_ok;
}

bool ready() { return sd_ok || lfs_ok; }
bool on_sd() { return sd_ok; }
fs::FS& fs() { return sd_ok ? *board::sd_fs() : (fs::FS&)LittleFS; }
const char* medium() { return sd_ok ? "microSD" : (lfs_ok ? "internal flash" : "none"); }

uint64_t total_bytes() {
  return sd_ok ? board::sd_total_bytes() : (lfs_ok ? LittleFS.totalBytes() : 0);
}
uint64_t used_bytes() {
  return sd_ok ? board::sd_used_bytes() : (lfs_ok ? LittleFS.usedBytes() : 0);
}

bool append_pain(int64_t t, int score) {
  char line[40];
  snprintf(line, sizeof line, "%lld,%d\n", (long long)t, score);
  return append_line("/pain.csv", "unix_utc,score\n", line);
}

bool append_pressure(int64_t t, float st, float sea, float tc, float hum) {
  char line[80];
  snprintf(line, sizeof line, "%lld,%.2f,%.2f,%.1f,%.1f\n", (long long)t, st, sea, tc, hum);
  return append_line("/pressure.csv", "unix_utc,station_hpa,sealevel_hpa,temp_c,humidity_pct\n", line);
}

void read_pain(const std::function<void(int64_t, int)>& fn) {
  read_lines("/pain.csv", [&](char* s) {
    char* c = strchr(s, ',');
    if (!c) return;
    int64_t t = atoll(s);
    int v = atoi(c + 1);
    if (t > 1600000000 && v >= 1 && v <= 5) fn(t, v);
  });
}

void read_pressure(const std::function<void(int64_t, float)>& fn) {
  read_lines("/pressure.csv", [&](char* s) {
    char* c1 = strchr(s, ',');
    if (!c1) return;
    char* c2 = strchr(c1 + 1, ',');
    if (!c2) return;
    int64_t t = atoll(s);
    float sea = atof(c2 + 1);
    if (t > 1600000000 && sea > 850 && sea < 1100) fn(t, sea);
  });
}

bool append_event(int64_t t, const char* kind, bool ok, const char* msg) {
  // A comma or a newline inside a message would invent a column or a row, and this file
  // is parsed by the web page and by anyone reading it with a spreadsheet.
  char clean[72];
  size_t j = 0;
  for (const char* p = msg; *p && j < sizeof clean - 1; ++p) {
    unsigned char c = (unsigned char)*p;
    clean[j++] = (c == ',' ? ';' : (c < 0x20 || c == 0x7F ? ' ' : (char)c));
  }
  clean[j] = 0;
  char line[128];
  snprintf(line, sizeof line, "%lld,%s,%d,%s\n", (long long)t, kind, ok ? 1 : 0, clean);
  return append_capped("/events.csv", "unix_utc,kind,ok,message\n", line,
                       cap_for(256UL * 1024, 8UL * 1024));
}

bool append_health(int64_t t, int rssi, bool wifi, uint32_t heap_kb, uint32_t psram_kb,
                   uint32_t uptime_s) {
  char line[64];
  snprintf(line, sizeof line, "%lld,%d,%d,%u,%u,%u\n", (long long)t, rssi, wifi ? 1 : 0,
           (unsigned)heap_kb, (unsigned)psram_kb, (unsigned)uptime_s);
  return append_capped("/health.csv",
                       "unix_utc,rssi,wifi,heap_kb,psram_kb,uptime_s\n", line,
                       cap_for(256UL * 1024, 8UL * 1024));
}

void read_health(const std::function<void(int64_t, int, bool, uint32_t, uint32_t,
                                          uint32_t)>& fn) {
  read_lines("/health.csv", [&](char* s) {
    char* f[6] = {s};
    int n = 1;
    for (char* c = s; *c && n < 6; ++c)
      if (*c == ',') { *c = 0; f[n++] = c + 1; }
    if (n < 6) return;
    const int64_t t = atoll(f[0]);
    if (t < 1600000000) return;
    fn(t, atoi(f[1]), atoi(f[2]) != 0, (uint32_t)atol(f[3]), (uint32_t)atol(f[4]),
       (uint32_t)atol(f[5]));
  });
}

void read_events(int tail, const std::function<void(int64_t, const char*, bool,
                                                    const char*)>& fn) {
  // Two passes rather than a buffer: the tail is wanted newest-last, the file is read
  // forwards, and a ring big enough for a few hundred rows is a few kB this does not
  // need to find. The file is capped, so a second read is cheap.
  int total = 0;
  if (tail > 0) read_lines("/events.csv", [&](char*) { ++total; });
  int skip = (tail > 0 && total > tail) ? total - tail : 0;
  int seen = 0;
  read_lines("/events.csv", [&](char* s) {
    if (seen++ < skip) return;
    char* c1 = strchr(s, ',');
    if (!c1) return;
    char* c2 = strchr(c1 + 1, ',');
    if (!c2) return;
    char* c3 = strchr(c2 + 1, ',');
    if (!c3) return;
    *c1 = *c2 = *c3 = 0;
    fn(atoll(s), c1 + 1, atoi(c2 + 1) != 0, c3 + 1);
  });
}

uint32_t diag_bytes() {
  return file_bytes("/events.csv") + file_bytes("/events.csv.1") +
         file_bytes("/health.csv") + file_bytes("/health.csv.1");
}

}  // namespace storage
