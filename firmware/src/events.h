// Diagnostic event log and health samples. Both are for the web admin interface only --
// nothing here reaches the screen, which keeps its single view (docs/decisions.md D-017).
//
//   /events.csv  unix_utc,kind,ok,message
//   /health.csv  unix_utc,rssi,wifi,heap_kb,psram_kb,uptime_s
//
// The health rows are a heartbeat as much as a measurement: the device can only write
// one while it is running, so a gap in them is downtime. That is what answers the user's
// "is this booted, yes or no" without any supply-rail hardware to measure.
#pragma once
#include <Arduino.h>

namespace events {

// Auth covers both halves of the access record: a page open (a correct password) and a
// wrong password. docs/decisions.md D-019.
enum class Kind : uint8_t { Boot, Wifi, Clock, Weather, Tap, Update, Auth, Card, Error };
const char* kind_name(Kind k);

// Call after storage::begin(), before the net task starts. Records the boot, including
// esp_reset_reason(), which is how a power cut is told apart from a watchdog or a crash.
void begin();

// printf-style, truncated to fit one ring slot. `ok == false` marks a failure, which the
// web view can filter on. Safe from either core: this only takes a mutex and copies into
// the ring, so a pain tap on the UI core never waits on the card.
void log(Kind k, bool ok, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

// Writes any ring entries not yet on the card. Call from the net task only -- this is the
// half that can block. Kept separate from log() for exactly that reason.
void flush();

// Appends one health row. Call from the net task, every HEALTH_EVERY_S.
void sample_health();

// Newest first, at most n entries, as a JSON array. Served by /api/events.
String recent_json(int n);

uint32_t logged();      // events recorded since boot, for the status page
uint32_t dropped();     // ring entries that wrapped before reaching the card

}  // namespace events
