#include "events.h"

#include <esp_heap_caps.h>
#include <esp_system.h>
#include <stdarg.h>
#include <time.h>

#include <atomic>

#include "config.h"
#include "net.h"
#include "storage.h"

namespace events {
namespace {

// 120 slots is about 9 KB of RAM and roughly the last hour of a busy unit. It only has to
// outlive the gap between log() and the net task's next flush(), which is milliseconds;
// the size is for the live web view, not for durability -- the card holds the history.
constexpr int RING = 120;
constexpr size_t MSG = 56;

struct Entry {
  int64_t t;
  Kind kind;
  bool ok;
  bool flushed;
  char msg[MSG];
};

Entry ring[RING];
int head = 0;          // next slot to write
int count = 0;         // slots in use, up to RING
uint32_t n_logged = 0, n_dropped = 0;
// Read without the mutex so flush(), which the net task calls every few milliseconds,
// costs one atomic load when there is nothing to write -- which is almost always.
std::atomic<int> n_pending{0};
SemaphoreHandle_t lock = nullptr;

struct Guard {
  Guard() { if (lock) xSemaphoreTakeRecursive(lock, portMAX_DELAY); }
  ~Guard() { if (lock) xSemaphoreGiveRecursive(lock); }
};

int64_t now_s() {
  const int64_t t = time(nullptr);
  // Before NTP lands the clock is nonsense, and a wrong timestamp is worse than none:
  // the web view shows these as "before clock set" rather than as 1970.
  return t >= timing::CLOCK_SANE_S ? t : 0;
}

const char* reset_reason_name() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SW:       return "software";
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_INT_WDT:  return "interrupt watchdog";
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_DEEPSLEEP:return "deep sleep";
    case ESP_RST_EXT:      return "external";
    default:               return "unknown";
  }
}

}  // namespace

const char* kind_name(Kind k) {
  switch (k) {
    case Kind::Boot:    return "boot";
    case Kind::Wifi:    return "wifi";
    case Kind::Clock:   return "clock";
    case Kind::Weather: return "weather";
    case Kind::Tap:     return "tap";
    case Kind::Update:  return "update";
    case Kind::Auth:    return "auth";
    case Kind::Card:    return "card";
    case Kind::Error:   return "error";
  }
  return "?";
}

void begin() {
  if (lock == nullptr) lock = xSemaphoreCreateRecursiveMutex();
  // The reset reason is the whole point of logging the boot: a power cut, a watchdog and
  // a panic all look identical from outside, and only this tells them apart.
  log(Kind::Boot, true, "booted %s, reset: %s", FW_VERSION, reset_reason_name());
}

void log(Kind k, bool ok, const char* fmt, ...) {
  Guard g;
  Entry& e = ring[head];
  if (count == RING && !e.flushed) {   // overwrote something never written out
    ++n_dropped;
    --n_pending;                       // it will never be flushed now; keep the count true
  }
  e.t = now_s();
  e.kind = k;
  e.ok = ok;
  e.flushed = false;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.msg, sizeof e.msg, fmt, ap);
  va_end(ap);
  head = (head + 1) % RING;
  if (count < RING) ++count;
  ++n_logged;
  ++n_pending;
  // Mirrored to the serial console at warn level so a failure is visible over USB too,
  // which is the only channel when the card or the network is the thing that broke.
  if (!ok) log_w("[%s] %s", kind_name(k), e.msg);
}

void flush() {
  if (n_pending.load() == 0 || !storage::ready()) return;
  for (int i = 0; i < RING; ++i) {
    // Oldest first, so the file stays in order.
    int idx = (head + i) % RING;
    char msg[MSG];
    int64_t t;
    Kind k;
    bool ok;
    {
      Guard g;
      Entry& e = ring[idx];
      if (e.flushed || (count < RING && idx >= count)) continue;
      e.flushed = true;      // claimed before the write, so a failed write is not retried
      --n_pending;
      t = e.t; k = e.kind; ok = e.ok;
      memcpy(msg, e.msg, sizeof msg);
    }
    storage::append_event(t, kind_name(k), ok, msg);
  }
}

void sample_health() {
  storage::append_health(now_s(), net::rssi(), net::connected(),
                         (uint32_t)(ESP.getFreeHeap() / 1024),
                         (uint32_t)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                         (uint32_t)(millis() / 1000));
}

String recent_json(int n) {
  if (n <= 0 || n > RING) n = RING;
  Guard g;
  String j = "[";
  int taken = 0;
  for (int i = 1; i <= count && taken < n; ++i) {       // newest first
    const Entry& e = ring[(head - i + RING * 2) % RING];
    if (taken) j += ",";
    j += "{\"t\":" + String((long long)e.t) +
         ",\"kind\":\"" + kind_name(e.kind) + "\"" +
         ",\"ok\":" + (e.ok ? "true" : "false") + ",\"msg\":\"";
    for (const char* p = e.msg; *p; ++p) {              // minimal JSON string escaping
      if (*p == '"' || *p == '\\') { j += '\\'; j += *p; }
      else if ((unsigned char)*p < 0x20) j += ' ';
      else j += *p;
    }
    j += "\"}";
    ++taken;
  }
  return j + "]";
}

uint32_t logged() { return n_logged; }
uint32_t dropped() { return n_dropped; }

}  // namespace events
