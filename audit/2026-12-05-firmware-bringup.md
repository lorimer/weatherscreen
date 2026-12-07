# 2026-12-05 -- first firmware bring-up on the CrowPanel

Changes applied to the live station. Companion to `audit/2026-12-05-sdcard-wipe.md`.

## State at the end

| | |
|---|---|
| Firmware | built from `609ce61`, flashed via `tools/flash.sh` (app only, 0x10000) |
| Card | 39 assets, 752 KB, `sdcard.sh --check` clean, manifest CRC32 verified |
| Settings | **preserved across the flash** -- no `nvs_open failed` in the boot log |
| I2C | `i2c: 2 device(s) answered: 0x18 0x5D` -- expander and touch |
| BME280 | not connected; the two remaining 259 lines are its probe at 0x76/0x77 |
| Boot log | 6 lines in 30 s |

## What was flashed, in order, and why each time

1. `firmware.factory.bin` at 0x0, twice, chasing the I2C diagnosis. The second of
   these **wiped `nvs`** and cost the user the Wi-Fi and location they had just entered
   on the device -- the merged image is contiguous across 0x9000..0xE000. That is what
   `tools/flash.sh` now exists to prevent, and the final flash of the day used it and
   preserved settings, which verifies the fix on hardware.
2. The I2C bus scan, the touch back-off, the pain colour ramp and the value-coloured
   trend line, the wordmark image, and the pre-NTP timestamp guard.

## Faults found on hardware and fixed

| Symptom | Cause | Fix |
|---|---|---|
| Log flooded, 80 lines/s, touch dead | `ESP_ERR_INVALID_STATE` (259) is a NACK, not a driver fault | boot bus scan; back off a non-answering GT911 to 1 Hz |
| Touch absent from the bus for 3 boots | never established; resolved after handling | D-008, accepted by the user |
| "memory card problem" | card never written | `tools/sdcard.sh` |
| Boot screen showed boxes, no text | wordmark drawn in `atk_b50`, a digits-only font | render it as artwork (D-010) |
| "Offline 20793 days" over the pressure | forecast stamped before NTP; `now - 0` | `timing::CLOCK_SANE_S` guard at both ends |
| Pain ramp read as blue + 3 purples + red | white-text-only rule forced a dark detour through purple | per-button numeral colour (D-009) |
| Purple too close to blue | dE 32.6, the tightest pair in the strip | `#BA15AA`, dE 67.4 |

## Still open

`OPEN.md` Q-002, Q-004. The 5-day history window is agreed but not implemented; note
that `lv_chart`'s `crowded_mode` is `point_cnt >= w`, so points must stay at or below
the chart's content width minus one. Orange/red is now the tightest pair at dE 35.6 and
has not been raised as a problem. `ui_fault.cpp` still has no host render.
