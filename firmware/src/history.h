// Central data store shared by the UI (core 1) and the network task (core 0).
// Holds raw taps and pressure samples, the latest weather, and the derived series
// the screen draws. Thread-safe.
#pragma once
#include <Arduino.h>

#include "pain.h"
#include "weather.h"

namespace history {

// The history window the two graphs share. 5 days at the user's request on 2026-12-05,
// up from 3: pressure systems move on a 2-5 day cycle, so three days often showed less
// than one, and correlating pain with a pressure change needs the whole swing in view.
//
// One sample per pixel is the point of the 30-minute step -- see CHART_W in ui_main.cpp,
// which derives the chart's width from SERIES_POINTS rather than the other way round.
constexpr int HISTORY_DAYS = 5;
constexpr int64_t SERIES_STEP_S = 1800;
constexpr int SERIES_POINTS = HISTORY_DAYS * 24 * 3600 / (int)SERIES_STEP_S + 1;  // 241

enum class Trend { Unknown, FallingFast, Falling, Steady, Rising, RisingFast };

struct Snapshot {
  uint32_t version = 0;
  weather::Data wx;                       // hourly_pressure left empty
  bool wx_valid = false;
  float pressure_inhg = NAN;              // current, sea-level
  Trend trend = Trend::Unknown;
  float pressure_series[SERIES_POINTS];   // inHg, NAN = no data
  float pain_series[SERIES_POINTS];       // 1..5, NAN = no data (line breaks)
  // Barometric outlook for wx.next[0..2]. The API's hourly pressure already runs five
  // days into the future -- it is fetched for the history graph and was simply never
  // read past "now" -- so this costs no extra request.
  float fc_pressure_inhg[3];              // local-noon sea level, NAN = unknown
  Trend fc_trend[3];                      // that day's net change
  int64_t series_end = 0;
  int32_t utc_offset_s = 0;
  Snapshot() {
    for (int i = 0; i < SERIES_POINTS; ++i) pressure_series[i] = pain_series[i] = NAN;
    for (int k = 0; k < 3; ++k) { fc_pressure_inhg[k] = NAN; fc_trend[k] = Trend::Unknown; }
  }
};

void begin();  // loads saved logs

// Called from the UI when a pain button is pressed.
void add_tap(int score);

// Called by the network task.
void add_sensor_reading(int64_t t, float station_hpa, float temp_c, float humidity, bool log_it);
void set_weather(const weather::Data& d);
void log_api_pressure_if_no_sensor(int64_t t);
void recompute();               // re-run analysis and rebuild series
bool needs_recompute();         // a new tap is waiting (debounced by caller)

// UI: copies the latest snapshot if its version differs from `have`.
bool snapshot_if_newer(uint32_t have, Snapshot* out);

// Web API helpers (JSON strings). Ranges are unix seconds [from, to); 0 = defaults.
String status_json();
String range_json();                              // first data point and now
String series_json(int64_t from, int64_t to);     // pressure + pain trend (+ taps if <= 31 days)
String daily_json(int64_t from, int64_t to);      // per-day pain and pressure stats
String profile_json(int64_t from, int64_t to);    // pain by hour of day
String correlation_json(int64_t from, int64_t to);// pressure change vs pain, lags 0-48 h
void write_daily_csv(Print& out, int64_t from, int64_t to);

// Diagnostics
size_t tap_count();
size_t pressure_count();
int64_t last_sensor_time();
float last_sensor_temp_c();
float last_sensor_humidity();

}  // namespace history
