#include "assets.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "assets_fs.h"
#include "assets_manifest.h"

#ifndef OMW_HOST
#include <esp_heap_caps.h>
#endif

namespace assets {
namespace {

// Where the generators' output lives on the card. 'S' is the driver registered by
// assets_fs.cpp; the logs stay at the root of the card, which this never touches.
constexpr char DIR[] = "S:/assets/";

// The .img container written by tools/lvimg.py, which documents the layout.
constexpr char IMG_MAGIC[4] = {'O', 'M', 'W', 'I'};
constexpr uint16_t IMG_VERSION = 1;
constexpr uint32_t IMG_HEADER = 16;

char err[128] = "assets not loaded";
bool ok = false;
uint32_t total = 0;

// ---------------------------------------------------------------- stand-ins
// A 2x2 patch of the background colour, and Montserrat for text. Neither should ever
// reach the glass: ui::begin() puts up the card diagnostic when begin() fails. They
// are here so that a routing mistake shows a blank area rather than crashing LVGL on
// a null pointer, which is a far worse way to find out.
const uint8_t placeholder_px[8] = {0x9D, 0xF7, 0x9D, 0xF7, 0x9D, 0xF7, 0x9D, 0xF7};

lv_img_dsc_t make_placeholder() {
  lv_img_dsc_t d = {};
  d.header.cf = LV_IMG_CF_TRUE_COLOR;
  d.header.w = 2;
  d.header.h = 2;
  d.data_size = sizeof placeholder_px;
  d.data = placeholder_px;
  return d;
}
const lv_img_dsc_t placeholder = make_placeholder();

// ---------------------------------------------------------------- helpers
// CRC32 as zlib and tools/gen_manifest.py compute it, a nibble at a time so that
// checking half a megabyte at boot costs milliseconds rather than a visible pause.
uint32_t crc32(uint32_t crc, const uint8_t* p, size_t n) {
  static const uint32_t tbl[16] = {
      0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
      0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
      0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  crc = ~crc;
  while (n--) {
    uint8_t b = *p++;
    crc = tbl[(crc ^ b) & 0x0F] ^ (crc >> 4);
    crc = tbl[(crc ^ (b >> 4)) & 0x0F] ^ (crc >> 4);
  }
  return ~crc;
}

void* big_alloc(size_t n) {
#ifdef OMW_HOST
  return malloc(n);
#else
  // Explicitly PSRAM: the images come to 385 KB, which internal RAM does not have.
  return heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
#endif
}

void fail(const char* file, const char* why) {
  snprintf(err, sizeof err, "%s: %s", file, why);
  log_e("assets: %s", err);
}

const Entry* find(const char* file) {
  for (size_t i = 0; i < MANIFEST_N; ++i)
    if (!strcmp(MANIFEST[i].name, file)) return &MANIFEST[i];
  return nullptr;
}

void path_of(char* out, size_t n, const char* file) { snprintf(out, n, "%s%s", DIR, file); }

// Reads a whole asset into a caller-owned buffer, checking it against the manifest.
// Returns the entry, or null with err set.
const Entry* slurp(const char* file, uint8_t** out) {
  const Entry* e = find(file);
  if (!e) {  // only reachable if assets.h and the manifest disagree
    fail(file, "not in the firmware's manifest");
    return nullptr;
  }
  char path[64];
  path_of(path, sizeof path, file);
  lv_fs_file_t f;
  if (lv_fs_open(&f, path, LV_FS_MODE_RD) != LV_FS_RES_OK) {
    fail(file, "not on the card");
    return nullptr;
  }
  uint8_t* buf = (uint8_t*)big_alloc(e->size);
  if (!buf) {
    lv_fs_close(&f);
    fail(file, "out of PSRAM");
    return nullptr;
  }
  uint32_t got = 0, br = 0;
  while (got < e->size && lv_fs_read(&f, buf + got, e->size - got, &br) == LV_FS_RES_OK && br)
    got += br;
  lv_fs_close(&f);
  if (got != e->size) {
    free(buf);
    fail(file, "short read");
    return nullptr;
  }
  if (crc32(0, buf, got) != e->crc32) {
    free(buf);
    fail(file, "corrupt, or written by another build");
    return nullptr;
  }
  *out = buf;
  total += got;
  return e;
}

// Same checks without holding the file in memory, for the fonts: LVGL's loader insists
// on opening the path itself, so verifying is a separate pass over the file. 143 KB of
// fonts read twice is a few tens of milliseconds, and the alternative is letting a
// truncated glyph table crash somewhere inside LVGL.
bool verify(const char* file) {
  const Entry* e = find(file);
  if (!e) {
    fail(file, "not in the firmware's manifest");
    return false;
  }
  char path[64];
  path_of(path, sizeof path, file);
  lv_fs_file_t f;
  if (lv_fs_open(&f, path, LV_FS_MODE_RD) != LV_FS_RES_OK) {
    fail(file, "not on the card");
    return false;
  }
  uint8_t buf[512];
  uint32_t crc = 0, seen = 0, br = 0;
  while (seen <= e->size && lv_fs_read(&f, buf, sizeof buf, &br) == LV_FS_RES_OK && br) {
    crc = crc32(crc, buf, br);
    seen += br;
  }
  lv_fs_close(&f);
  if (seen != e->size) {
    fail(file, "wrong size for this firmware");
    return false;
  }
  if (crc != e->crc32) {
    fail(file, "corrupt, or written by another build");
    return false;
  }
  total += seen;
  return true;
}

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t rd32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool load_img(const char* file, const lv_img_dsc_t** dst, lv_img_dsc_t* slot) {
  uint8_t* buf = nullptr;
  const Entry* e = slurp(file, &buf);
  if (!e) return false;
  if (e->size < IMG_HEADER || memcmp(buf, IMG_MAGIC, 4) != 0 || rd16(buf + 4) != IMG_VERSION) {
    free(buf);
    fail(file, "not an .img file this firmware understands");
    return false;
  }
  const uint16_t w = rd16(buf + 8), h = rd16(buf + 10);
  const uint32_t len = rd32(buf + 12);
  if (len != e->size - IMG_HEADER || (uint32_t)w * h * 2 != len) {
    free(buf);
    fail(file, "header does not match its pixel data");
    return false;
  }
  slot->header.cf = (uint8_t)rd16(buf + 6);
  slot->header.always_zero = 0;
  slot->header.reserved = 0;
  slot->header.w = w;
  slot->header.h = h;
  slot->data_size = len;
  slot->data = buf + IMG_HEADER;  // 2-byte aligned, which RGB565 needs
  *dst = slot;
  return true;
}

bool load_font(const char* file, const lv_font_t** dst) {
  if (!verify(file)) return false;
  char path[64];
  path_of(path, sizeof path, file);
  lv_font_t* f = lv_font_load(path);
  if (!f) {
    fail(file, "LVGL rejected it");
    return false;
  }
  *dst = f;
  return true;
}

}  // namespace

// The pointers the UI draws with, aimed at the stand-ins until the card is read.
#define ASSET_X_FONT(n) const lv_font_t* n = &lv_font_montserrat_28;
#define ASSET_X_IMAGE(n) const lv_img_dsc_t* n = &placeholder;
ASSET_FONTS(ASSET_X_FONT)
ASSET_IMAGES(ASSET_X_IMAGE)
#undef ASSET_X_FONT
#undef ASSET_X_IMAGE

namespace {

struct FontSlot {
  const char* file;
  const lv_font_t** dst;
};
struct ImageSlot {
  const char* file;
  const lv_img_dsc_t** dst;
};

const FontSlot FONT_SLOTS[] = {
#define ASSET_X_FONT(n) {#n ".font", &n},
    ASSET_FONTS(ASSET_X_FONT)
#undef ASSET_X_FONT
};
const ImageSlot IMAGE_SLOTS[] = {
#define ASSET_X_IMAGE(n) {#n ".img", &n},
    ASSET_IMAGES(ASSET_X_IMAGE)
#undef ASSET_X_IMAGE
};

constexpr size_t N_FONTS = sizeof FONT_SLOTS / sizeof FONT_SLOTS[0];
constexpr size_t N_IMAGES = sizeof IMAGE_SLOTS / sizeof IMAGE_SLOTS[0];

// The descriptors LVGL is handed. Static rather than allocated: there is exactly one
// per image for the life of the unit, and this way the pixel pointer is the only thing
// that has to come from PSRAM.
lv_img_dsc_t img_slots[N_IMAGES];

}  // namespace

bool begin() {
  // The firmware and the card have to agree on the whole set, so a count mismatch is
  // caught here rather than as a missing file halfway through.
  static_assert(N_FONTS + N_IMAGES == MANIFEST_N,
                "assets.h and assets_manifest.h disagree: re-run tools/gen_assets.sh");

  uint32_t t0 = millis();
  total = 0;
  if (!register_fs()) {
    snprintf(err, sizeof err, "no card or filesystem to read assets from");
    log_e("assets: %s", err);
    return false;
  }
  for (size_t i = 0; i < N_FONTS; ++i)
    if (!load_font(FONT_SLOTS[i].file, FONT_SLOTS[i].dst)) return false;
  for (size_t i = 0; i < N_IMAGES; ++i)
    if (!load_img(IMAGE_SLOTS[i].file, IMAGE_SLOTS[i].dst, &img_slots[i])) return false;

  ok = true;
  err[0] = 0;
  log_i("assets: %u fonts, %u images, %u bytes in %u ms", (unsigned)N_FONTS,
        (unsigned)N_IMAGES, (unsigned)total, (unsigned)(millis() - t0));
  return true;
}

bool ready() { return ok; }
const char* error() { return err; }
uint32_t bytes_loaded() { return total; }

}  // namespace assets
