// Board bring-up: I2C, IO expander, RGB LCD, GT911 touch, backlight, LVGL glue.
#pragma once
#include <FS.h>
#include <stdint.h>

namespace board {

// Initialises I2C, the IO expander, touch, LCD and LVGL. Returns false on a fatal error.
bool begin();

// Backlight 0..100 %. Never fully off (minimum 3 %).
void set_backlight(uint8_t percent);
uint8_t backlight();

// Turns the picture and touch 180 degrees, for a unit standing the other way up.
void set_flipped(bool on);

// Mounts the board's card slot, however it happens to be wired: SDMMC behind an IO
// expander on one board, plain SPI on another, absent on a bring-up rig. Returns false
// when there is no card or no slot, and storage then falls back to internal flash.
// Replaces the old has_sd_slot()/sd_cs_high() pair, which only made sense for one board.
bool mount_sd();

// The mounted card's filesystem, or nullptr when mount_sd() did not succeed.
fs::FS* sd_fs();

// Bytes on the mounted card. Zero when there is none.
uint64_t sd_total_bytes();
uint64_t sd_used_bytes();

// LVGL is not thread-safe: every LVGL call outside the UI loop must hold this lock.
bool lvgl_lock(uint32_t timeout_ms = 1000);
void lvgl_unlock();

// Run LVGL timers; call from loop().
void lvgl_tick();

// The panel's own frame buffer, RGB565, lcd::W x lcd::H, row-major, no padding -- what
// is physically on the glass, already rotated if set_flipped() is on, and whatever screen
// is showing (boot and fault screens included, since they are drawn the same way). Served
// by the web Screen view. nullptr on a board whose buffer cannot be read back.
//
// Hold lvgl_lock() while reading it, or a frame can be caught half drawn.
const uint16_t* frame_buffer();

// Touch diagnostics for the web status page.
uint32_t touches_accepted();
uint32_t touches_filtered();

}  // namespace board
