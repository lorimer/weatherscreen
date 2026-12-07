// Append-only CSV logs on the microSD card, falling back to internal flash (LittleFS)
// when no card is present. Raw data is never edited or deleted by the firmware.
//
//   /pain.csv      unix_utc,score
//   /pressure.csv  unix_utc,station_hpa,sealevel_hpa,temp_c,humidity_pct
//
// The two diagnostic logs are the exception to "never deleted": they are not the user's
// data and they would otherwise grow without bound, so each is capped and rolls over to
// a single .1 file (events.h explains what they are for).
//
//   /events.csv    unix_utc,kind,ok,message
//   /health.csv    unix_utc,rssi,wifi,heap_kb,psram_kb,uptime_s
#pragma once
#include <Arduino.h>
#include <FS.h>

#include <functional>

namespace storage {

bool begin();                 // mount SD, else LittleFS
bool ready();   // false when there is neither a card nor a filesystem
bool on_sd();
fs::FS& fs();
const char* medium();         // "microSD" or "internal flash"
uint64_t total_bytes();
uint64_t used_bytes();

bool append_pain(int64_t t, int score);
bool append_pressure(int64_t t, float station_hpa, float sea_hpa, float temp_c, float hum);

// t == 0 means "before the clock was set"; the row is still written, with a 0 stamp.
// Commas and control characters in msg are replaced, so a message can never split a row.
bool append_event(int64_t t, const char* kind, bool ok, const char* msg);
bool append_health(int64_t t, int rssi, bool wifi, uint32_t heap_kb, uint32_t psram_kb,
                   uint32_t uptime_s);

// Calls fn for each parsed line (oldest first).
void read_pain(const std::function<void(int64_t, int)>& fn);
void read_pressure(const std::function<void(int64_t, float sea_hpa)>& fn);
void read_health(const std::function<void(int64_t, int rssi, bool wifi, uint32_t heap_kb,
                                          uint32_t psram_kb, uint32_t uptime_s)>& fn);

// Only the last `tail` rows, oldest first. kind and msg point at a scratch buffer that is
// reused on the next call, so copy anything you keep. tail <= 0 means every row.
void read_events(int tail,
                 const std::function<void(int64_t, const char* kind, bool ok,
                                          const char* msg)>& fn);

// Both diagnostic files, including any rolled .1, for the storage figures on the web page.
uint32_t diag_bytes();

}  // namespace storage
