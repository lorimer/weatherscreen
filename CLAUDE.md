# CLAUDE.md: project context for Claude Code

This file hands over the full context of the design conversation that produced this
repo. Read it before changing anything. The README is user-facing; this file is for
whoever (human or AI) continues development.

## What this is

**Old Man Weather** (the name, used everywhere: the boot screen, the web page, the HTTP
auth realm and the default device name `oldmanweather-xxxx`).

A 7" ESP32-S3 tabletop weather station for an **elderly family member**. Built on the
**Elecrow CrowPanel ESP32 HMI 7.0"** (800x480) since 2026-12-04; see "The board changed".
It shows the internet forecast, logs barometric pressure, and lets him log pain (1-5)
with one tap, so pain can be correlated with pressure changes. Family members maintain
it remotely over VPN through the web UI, **including firmware updates**: the fonts and
artwork were moved onto the microSD card to leave room for two app slots on this
board's 4 MB. `docs/SDCARD.md`, `docs/FLASH_BUDGET.md`.

Spec doc (Claude Docs artifact, may be out of date in small details):
https://claude.ai/artifact/SgFygNMMvvXpWQ6WgSL6Pc
Approved screen mockup (Claude Design artifact): https://claude.ai/artifact/RAsStMi68Cq138KQC3gu2n
Logo and boot screen (Claude Design canvas "Old Man Weather - Logo"):
https://claude.ai/artifact/3aJ42WvrSd87xt9uVHgQEn -- four static artboards, no animation.
Direction A (cloud gent) is the chosen one; its Boot artboard is exported to
`docs/boot_screen_reference.png` and reproduced in firmware by `tools/gen_logo.py`.

## Status (as of v1.6.0, 2026-12-07)

- **In production, running 1.6.0.** The station is in service in the family member's
  home and the only way to it is OTA over the VPN. 1.6.0 went on 2026-12-07 and every
  check on it passed (`audit/2026-12-07-ota-1.6.0.md`): the event log, the health
  heartbeat and the three web-only tabs it added -- Screen, Status, Log -- all work on
  the device. 1.4.1 was the previous image; 1.5.0 and 1.5.1 were never flashed.
- **What this means for every change from here**: it ships by OTA to a unit someone
  depends on. Rollback covers an image that fails to boot, not one that boots and
  misbehaves, and an asset change needs the card rewritten in the same visit -- inside a
  case designed never to be opened again.
- The firmware has run on the CrowPanel since 2026-12-05 (see "What the first flash
  found"). Before that it ran only on the bring-up rig: `env:tdisplay` brings the
  firmware up on a LilyGO T-Display-S3 (a 320x170 panel), with the real UI rendered into
  a PSRAM canvas and shown scaled. See docs/TEST_RIG.md, and "What the hardware bring-up
  found" below for what it caught.
- That rig cannot weigh down the product, and this is a constraint to keep: no
  production file branches on `BOARD_TDISPLAY_S3` and the rig's two files are excluded
  by `build_src_filter`. It now costs production nothing at all -- the shared API it
  needs, `board::mount_sd()` and friends, is API production wanted anyway. If the rig
  ever needs something more, add a public API production would want -- not a hook.
- Verified off-device:
  - the firmware compiles (PlatformIO, 71 % of the CrowPanel's 3 MB app slot);
  - the analysis has host unit tests (`test_pain.cpp`, `test_trends.cpp`), and the
    Python port in `tools/analyze.py` matches the C++ exactly;
  - the screens were rendered from the real LVGL code on a PC (`firmware/test/host`);
  - the web page was tested in headless Chrome against a mock API (`firmware/test/web`);
  - the case was measured and checked against **Elecrow's** STEP model -- clearances
    when seated and the insertion path of both parts.
- **The case has been printed** (2026-12-05, X1 Carbon, both parts on one plate). It
  fits and goes together as designed. Two faults, both in the body and both now fixed:
  the wall was opened at the battery socket instead of the USB-C port, and the sensor
  pocket undercut the left buttress. See "What the first print found".
- Still open on the hardware side: no BME280 is wired yet, so pressure comes from the
  hourly API values; the revised body (USB-C window, no sensor pocket) has not been
  printed, and whether it gets reprinted or the printed one gets cut is `OPEN.md` Q-003;
  touch dying for three boots and then recovering is unexplained (Q-005).

### What the first flash on the CrowPanel found (2026-12-05)

Flashed the real product board for the first time (esptool straight onto the erased
chip, `firmware.factory.bin`). It boots and the app runs. Three things, and the first
one is a lesson about reading error codes rather than pattern-matching them:

1. **`ESP_ERR_INVALID_STATE` (259) from the I2C HAL means a plain NACK**, not a driver
   fault. The log filled with `i2cWriteReadNonStop(): ... [259] ESP_ERR_INVALID_STATE`
   at 80 lines a second, which reads exactly like a broken driver, and the first guess
   here was that Arduino-ESP32 3.x could not do a repeated start. It can. In IDF 5.5
   `i2c_master.c`, `s_i2c_transaction_start()` ends with
   `if (atomic_load(&i2c_master->status) != I2C_STATUS_DONE) ret = ESP_ERR_INVALID_STATE;`
   -- a bare assignment with no message -- and the ISR sets a non-DONE status on
   `I2C_LL_INTR_NACK`. So an absent device, an arbitration loss and a timeout all
   surface as 259. `ESP_ERR_NOT_FOUND` comes only from `i2c_master_probe()`, which is
   why `board::begin()` now scans the bus with zero-length transactions and prints what
   answered. **Do not read 259 as a driver bug. Scan the bus first.**

2. **Touch was dead for three boots, then started working on its own.** For the first
   three boots the scan reported `i2c: 1 device(s) answered: 0x18` -- the PCA9557 and
   nothing else, no GT911 at 0x5D or 0x14. The expander was provably fine throughout:
   its registers read back `cfg(0x03)=0xFE`, `out(0x01)=0xFD`, which is bit 0 an output
   driven high (reset released) and bit 1 handed back as an input, exactly what
   `reset_panel_and_touch()` asks for. A diagnostic tried five reset variations -- ours,
   Elecrow's (all eight expander pins driven as outputs, which their
   `Out.setMode(IO_OUTPUT)` does and ours did not), INT held high to select 0x14, and
   both with much longer delays -- and the GT911 answered in none of them.

   After the board had been handled a few times to get the SD card in and out, it came
   up as `i2c: 2 device(s) answered: 0x18 0x5D` and touch has worked since. So the
   firmware and the address sequence were right all along, and the fix was mechanical.
   **This is logged as an intermittent, `OPEN.md` Q-005, not as closed** -- an input
   that disappears is the worst failure this product can have, because touch is the only
   input and the user cannot diagnose it.

3. **The SD card was blank**, so the firmware put up the card diagnostic exactly as
   designed: `assets: atk_b131.font: not on the card`. Working as intended, but a card
   has to be written with `tools/sdcard.sh` before a first boot means anything. Once the
   card was written the station booted properly: the boot screen, then the UI, with
   touch working. **`lv_font_load` off the card into PSRAM therefore works on real
   hardware**, which until now had only ever been exercised in the host renderer.

No BME280 answered either, which is expected -- nothing is wired to the HY2.0 header
yet. Once one is, it should appear in the boot scan at 0x76 or 0x77.

Measured from the chip while in there, since the 4 MB has driven so much of this
design: `Features: Embedded PSRAM 8MB (AP_3v3)`, and flash `c8:4016` = GD25Q32,
**4 MB confirmed**. The flash budget was necessary; RAM never was.

### What the hardware bring-up found (2026-11-07)

Running on a real ESP32-S3 found three things that no amount of off-device checking had:

1. **The forecast never parsed.** Open-Meteo sends the forecast chunked; see the gotcha
   below. The screen would have been permanently empty on the 7B too.
2. **The pain trend was not smooth.** Three discontinuities in the estimator put jumps
   of over 2 points (on a 1-5 scale) between adjacent 30-minute samples. Fixed; see the
   algorithm notes.
3. **Press-and-hold and colour order** on the rig itself, which are rig-specific.

The lesson worth keeping: the off-device checks all passed while the product did not
work. Compiling, unit tests, host-rendered screens and a mocked web page between them
missed a dead network path and a visibly broken graph.

## Requirements the user gave (keep these; they were explicit)

**Hardware**
- ESP32-based, cheap, available on Amazon, a 7"+ display for older eyes.
- Originally **Waveshare ESP32-S3-Touch-LCD-7B** (1024x600), picked for its resolution.
  Supply problems made it unobtainable, so the product board is now the **Elecrow
  CrowPanel ESP32 HMI 7.0"** (800x480). The Waveshare still builds as `env:waveshare`.
  The resolution the user originally wanted is therefore NOT what shipped -- the layout
  was rescaled, not redesigned, so the type is the same physical size on the glass.
- Sensor: BME280 (BMP280 works too). microSD for logs. USB-C power.

**Usability is the #1 priority**
- One screen only. No menus, modes or pop-ups the user can get lost in or stuck on.
- **A plain tap is the only gesture.** No long-press, double-tap or confirm. The user
  said these "are all going to cause frustration and anger".
- Accidental taps are fixed in the **statistics**, never by making the UI stricter.
  There is no undo button (one more thing to mis-tap).
- About 85 % of use is in daytime: prioritise day readability. Night = **dim only**; the
  colours never change.
- Clean, clear, attractive, large type. Light theme, Atkinson Hyperlegible font.
- No weather alerts (they "will just cause unneeded concern and worry").
- Imperial units. Sea-level-adjusted pressure.

**Layout (user-specified, approved in the mockup)**
- Left ~600 px: current weather + 3-day forecast.
- Middle ~300 px: pressure (value, trend, 72 h graph) with the pain **trend line** below
  it, stacked on a shared time axis, evenly spaced vertically. The user asked for 3 days
  on both, with day gridlines (2026-11-07).
- Right ~122 px: five always-visible pain buttons, 5 (top, "Worst") to 1 (bottom,
  "Least"), with numbers. Coloured **blue (1) to red (5)**: the user changed this from
  green-to-red on 2026-11-07. Red/green is the pair most often confused, and the ramp
  also steps in lightness so it reads without colour at all.
- The pain history is shown as a **line** of calculated values, never individual points.

**Pain analysis (user's statistical requirements)**
- He may tap many times a day, inconsistently, or rarely. **Adapt to the usage level.**
  Don't penalise single taps when use is sparse.
- A day with 57 taps must not drown out a day with 1: each day counts once.
- Don't simply "keep the last tap". Look at the data over time: in "2, 2, 5" the 5 is
  likely a mis-tap; in "5, 5, 5" all three are real. Judge anomalies against the trend
  over hours and days, not seconds or minutes.
- Raw taps are never modified; only the weights change.

**Maintenance**
- Web management UI + OTA, reachable over VPN. First-time setup on the device with an
  on-screen keyboard (Wi-Fi, location, maintenance password).
- Settings open with a **10-second hold on the date/time** (the user liked this; it's a
  maintainer-only gesture).
- Auto-dimming by sunrise and sunset.
- One unit now, but build for **more units in other locations** later (per-device name,
  hostname and location).
- Long-term trending in the web UI: longer periods, more detail (done in v1.1.0).

**Case**
- 3D printed, **tabletop**, bezel flush with the glass (no lip to catch a finger near the
  right-edge buttons), heavy and stable so taps don't tip or slide it, the BME280 away
  from the electronics' heat.

**User preferences for working with them**
- Short answers. Lead with a TL;DR. Use tables for comparisons. No filler or praise.
- Challenge their assumptions. Say so when you're uncertain. Ask when an ambiguity
  matters.

## Architecture

```
firmware/src/
  main.cpp        setup/loop; watchdog 30 s; marks the OTA image valid after 60 s (rollback)
  config.h        pins, panel timing, IO-expander bits, colours (match the mockup)
  board.h         the board API every board layer implements, including
                  frame_buffer(), which the web Screen view reads
  board_crowpanel.cpp  THE PRODUCT BOARD: Elecrow CrowPanel 7.0" (env station)
  board.cpp       Waveshare 7B (env waveshare), kept building in case one turns up
  gt911.*         GT911 register access + the invisible touch filter, shared by both
                  (only the reset sequence differs, and that stays per board)
  board_tdisplay.cpp, testrig.cpp   bring-up rig only (env tdisplay, never production)
  ui.*            routing, sunrise/sunset dimming, OTA overlay
  ui_boot.cpp     boot screen: the Old Man Weather mark, then the wordmark bar
  ui_main.cpp     main screen (the layout above); pain buttons fire on PRESSED
  ui_setup.cpp    first-time wizard, maintenance menu, custom on-screen keyboard
  ui_fault.cpp    the screen shown when the card's assets cannot be loaded; drawn with
                  LVGL's built-in Montserrat, never with the assets it is reporting on
  ui_common.h     LVGL helpers
  assets.*        the fonts and images, loaded from /assets on the card at boot; the one
                  list of what must be there is the X-macro in assets.h
  assets_fs.*     LVGL fs driver 'S' over storage (test/host/lv_fs_host.cpp is the other
                  implementation, so the host renderer uses the real loader)
  assets_manifest.h  generated: size + CRC32 of every asset, checked before use
  net.*           core-0 task: Wi-Fi (+ AP fallback after 30 min offline), NTP, weather
                  schedule, sensor sampling, analysis refresh, mDNS, ArduinoOTA, web
  web.*           WebServer on :80, Basic auth user "admin"; API + firmware upload
  web_page.h      the single-page web UI (self-contained SVG charts, no CDN)
  weather.*       Open-Meteo forecast + geocoding (HTTPS, setInsecure on purpose)
  sensor.*        minimal BME280/BMP280 driver (0x76/0x77) + sea-level reduction
  storage.*       append-only CSVs on the card (SPI), small LittleFS fallback
  events.*        diagnostic event log (RAM ring -> /events.csv) and the health
                  heartbeat (/health.csv). log() is safe from either core; flush() is
                  net-task only. Web admin only -- nothing here reaches the screen
  history.*       thread-safe data store; snapshot for the UI; JSON for the web API
  pain.*          pain analysis (plain C++, host-tested)
  trends.*        long-term aggregates (plain C++, host-tested)
  settings.*      NVS-backed settings
  favicon.h       generated (tools/gen_favicon.py); the only generated asset still in
                  flash, because the web UI has to work with no card
firmware/assets/  what goes on the card: 14 .font + 24 .img, committed so a card can be
                  written without Node or Pillow (tools/gen_assets.sh, tools/sdcard.sh)
firmware/test/    test_pain.cpp, test_trends.cpp, host/ (screen renderer), web/ (mock API + Playwright)
case/case.py      CadQuery: body + retainer, no fasteners; --check measures clearances
                  and both insertion paths against Elecrow's STEP
tools/analyze.py  Python port of the analysis (verified identical output)
```

Threads: the **LVGL/UI runs in the Arduino loop on core 1**; everything network,
sensor and analysis runs in the **net task on core 0**. Shared data goes through
`history` (recursive mutex) and `std::atomic` flags. Any LVGL call from outside the UI
loop must hold `board::lvgl_lock()`.

### Pain algorithm (pain.cpp, mirrored in tools/analyze.py)
1. Density weight = 1 / (taps within ±1.5 h): a burst counts as one episode.
2. Locally weighted regression trend (tricube, ±12 h). The slope term is damped by
   `trust = max(0, 1 - 2|xm|/h)`, where `xm` is the weighted mean offset of the nearby
   taps, so the fit slides continuously from local-linear in the middle of the data to
   the local mean at the edges and at "now" (which is what avoids wild extrapolation).
   The kernel widens smoothly to `max(bandwidth, gap)` rather than stepping to `gap_h`.
   **Both of these exist to keep steps out of the drawn line**: the earlier on/off test
   for "data on both sides" made the estimator change form as the sample time swept
   past a tap, which put jumps of over 2 points between adjacent 30-minute samples.
3. Robust reweighting: bisquare on the residual with cutoff = max(2.5, 4 × MAD).
   Outlier power scales with nearby evidence (other taps within ±12 h / 2), so sparse
   use isn't penalised. 4 iterations.
4. Line breaks where no tap is within 18 h. Daily value = mean of the trend over the day.
- Known trade-off (accepted by the user): a genuine one-off spike looks the same as a
  mis-tap.
- **Change pain.cpp and analyze.py together**, then re-run the parity check (see the
  commands below).

### Data files (on SD or LittleFS)
- `/pain.csv`: `unix_utc,score`
- `/pressure.csv`: `unix_utc,station_hpa,sealevel_hpa,temp_c,humidity_pct`. Rows with an
  empty or nan station value are hourly API pressure, logged only when no sensor is
  present.
- `/events.csv`: `unix_utc,kind,ok,message`, and `/health.csv`:
  `unix_utc,rssi,wifi,heap_kb,psram_kb,uptime_s`, one row every 5 minutes. **These two
  are the only files the firmware ever deletes from**: each is capped (256 kB on a card,
  8 kB on the LittleFS fallback) and rolls to a single `.1`. A `t` of 0 means the row was
  written before NTP landed. `docs/decisions.md` D-018.

### Web API (all Basic auth)
`/api/status`, `/api/settings` (GET/POST), `/api/geocode?q=`, `/api/restart` (POST),
`/api/range`, and `/api/series|daily|profile|correlation?from=&to=` (unix seconds;
`hours=` also accepted), `/api/events?n=`, `/api/health?hours=|from=&to=`,
`/export/pain.csv|pressure.csv|daily.csv?from=&to=`, `/export/events.csv`,
`/export/health.csv`, `/update` (POST multipart firmware).

Plus `/screen.bmp?scale=1|2|4`: a 24-bit BMP of the panel's frame buffer, which is what
is physically on the glass (`docs/decisions.md` D-021).

The page has seven tabs: Overview, Trends, Screen, Status, Log, Settings, Data & updates.
Status (the health metrics) and Log are v1.5.0, Screen is v1.6.0, and all three are
web-only by decision (`docs/decisions.md` D-017). The Status tab was called Health until
D-020.

## The board changed (2026-12-04)

The Waveshare 7B could not be sourced. The product is now the **Elecrow CrowPanel ESP32
HMI 7.0"**, module DIS08070H. What that cost, and what to know:

- **800x480, not 1024x600.** The approved layout was scaled by 800/1024 rather than
  redesigned. Both panels are 7 inch, so equal pixel fractions are equal physical sizes
  and the type is as large on the glass as the mockup had it. Columns are
  468 + 2 + 233 + 2 + 95. Fonts, icons and the boot mark were regenerated at the new
  sizes; the font names carry their pixel size, so they all changed.
- **4 MB of flash, not 16 MB**, which is why the fonts and artwork are on the card
  (2026-12-04, at the user's instruction). The app went 2,246,882 -> 1,705,666 and
  `partitions_4mb.csv` went back to two 1,966,080 slots, so OTA with rollback works.
  13 % headroom. The next lever, if it is ever needed, is `lv_font_montserrat_48`:
  98 KB for one check-mark glyph. `docs/FLASH_BUDGET.md` sets out both ways to remove
  it and what each costs.
- **The card is required**, and the firmware refuses one that does not match the build
  (size + CRC32 per file) rather than drawing with the wrong font. Changing any asset
  means reflashing and rewriting the card together -- an OTA alone will not do it.
  `docs/SDCARD.md`.
- **The card slot is SPI**, not SDMMC behind an expander, so `board::has_sd_slot()` and
  `board::sd_cs_high()` became `board::mount_sd()`/`sd_fs()`/`sd_total_bytes()`/
  `sd_used_bytes()`. storage.cpp no longer knows how any slot is wired.
- **USB-C is on the LEFT edge**, at the **upper** of the two sockets there -- centred on
  y = -0.41, level with the middle of the screen. The lower one, 28.3 mm (1.11 in) down,
  is the **battery socket**; mixing them up cost a print (see the gotchas). There is a
  third block of the same kind on the bottom edge, unused here. The card inserts from
  the bottom edge. The HY2.0 headers (I2C for the BME280) are along the top.

## The case: no fasteners (2026-12-04)

The user had no screws on hand and asked whether the case could do without them, then
chose the unconstrained version of that: **one big part is fine, awkward assembly is
fine, and the SD card never has to come out again** ("once this works, it will likely
never be touched again"). An X1 Carbon prints it. So the case is now:

- **body** -- the whole case in one piece: bezel, board cavity, back, base, ballast well
  and sensor pocket. The top is **open**: every pocket runs out through the top face.
- **retainer** -- drops into the same opening after the board, four ribs pressing the
  back of the PCB, edges running in grooves in the side walls, top flange closing the
  slot and becoming the top strip of the bezel. Held in by its own weight.

Vertical insertion is the whole trick. A rib that the board slides *along* never has to
be flexed, snapped or threaded past anything, so no part of this design depends on the
fatigue behaviour of printed plastic. What it costs: a rib at a given x is swept by the
**entire height** of the board, so it is only legal in a corridor that is clear for all
of it -- which is why the rib positions are measured (`CORRIDORS` in `case.py`) rather
than chosen. The case leans back 18 degrees, so 31 % of the display's weight presses it
onto those ribs and 95 % shears down into the cavity floor; nothing has to grip.

### Three faults the old screwed design had, found while replacing it

Worth recording because `--check` found none of them until it was asked the right
question:

1. **The board could not be installed at all.** The back opening was 150 x 78 (169 mm
   diagonal) and the front recess 165.6 mm, against a 181 mm board. It had never been
   checked for an insertion *path*, only for clearance once seated. `--check` now
   samples both parts being lowered in from 120 mm clear.
2. **The "locating lip" the README told you to tighten the screws against did not
   exist.** The 181.7 mm board-cavity cut had removed it. The four M3 bosses were the
   only front-to-back datum there was, so deleting the screws meant inventing a
   replacement datum, not just deleting features.
3. **The card could never be withdrawn** -- the base plate crosses the bottom of the
   board, 96.7 mm^3 of it, and the card got 5.2 mm of its 15 mm travel. Now a stated
   property rather than a surprise: write the card before assembly.

And three the new design introduced, all found by reasoning about the print rather than
the fit, and all fixed here:

- Printed base down, the back wall stands 18 degrees off vertical, so the single 150 mm
  service opening became a 150 mm lintel to bridge. Now three 46 mm openings.
- The shell's underside is only 18 degrees off *horizontal*, leaning out over a 22 mm
  wedge of air above the base. Now filled with a ramp -- and the base widened from 170
  to the shell's full 191.7 mm, so the shell no longer starts in mid-air either side.
- The retainer's flange reached 5 mm behind its own plate, so the part could not lie
  flat on anything. That 4.7 mm of dead space moved into the body (a ledge across the
  top of the back wall, which also closes what would have been a 5 mm slot across the
  top face), and the retainer now prints flat, plate down, ribs up, with nothing
  overhanging but the 2.1 mm the bezel lip cantilevers off the flange.

### What the first print found (2026-12-05)

It printed and assembled correctly -- board down the track, retainer in behind it,
gravity holding both. What six hours on a plate found that no check had:

1. **The USB-C wall opening was cut at the wrong connector.** The left edge carries two
   look-alike blocks and the case opened onto the lower one, the battery socket, leaving
   the USB-C port walled in 28.3 mm higher up. `--check` had never asked whether a plug
   could reach anything; it only asked whether the parts collided. It now pushes a
   7.5 x 13 mm right-angle-plug envelope through the aperture.
2. **The sensor pocket undercut the left buttress.** The pocket's hollow interior cut
   through the cheek that carries the screen's lean, so the top of that cheek bridged
   over the void -- the one overhang on the part. The user's call was to delete the
   pocket outright rather than reshape it (`docs/decisions.md` D-003), which leaves the
   cheek solid from the plate to the bed. The sensor then moved into the ballast well,
   which grew 33 mm to the left to make room for a vented bay without spending any of
   the ballast (D-004).

The lesson is the same one the firmware bring-up taught: the checks all passed while the
product did not work, because they tested what had been thought of. Both of these are
now checked, and the first one is checked by pushing a *plug* through rather than by
re-reading the coordinates that were wrong in the first place.

## Hardware facts: Elecrow CrowPanel 7.0" (from github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480)
- ESP32-S3-WROOM-1-N4R8: 4 MB flash, 8 MB octal PSRAM. Partition table
  `partitions_4mb.csv`: two 1,966,080 app slots, 128 KB LittleFS, 64 KB core dump.
- 800x480 RGB565, EK9716BD3 + EK73002ACGB, 15 MHz pixel clock, `pclk_active_neg = 1`.
  Pins in `config.h`.
- I2C SDA 19 / SCL 20, shared by the GT911 (0x5D), the PCA9557 (0x18) and the I2C
  header. **The PCA9557 is a stock expander, not Waveshare's CH32V003**: config register
  0x03 where a 1 bit is an INPUT, output register 0x01. IO0 is the shared LCD + touch
  reset, IO1 is the touch interrupt, held low across the rising edge of reset so the
  GT911 answers at 0x5D instead of 0x14. Elecrow added this in their V3.0 revision to
  stop touch failing at power-on; the delays are load-bearing.
- Backlight is plain PWM on GPIO 2 and is **not** inverted, unlike the Waveshare.
- TF card on SPI: SCK 12, MOSI 11, MISO 13, CS 10.
- Mechanical, measured from their STEP with `case.py --check`, not from the outline
  drawing. Body-local coords: X right, Y up the screen, Z toward the viewer, Z = 0 at
  the front of the glass.
  - Display module 164.86 x 100.55 with **square corners** (no corner radius).
  - PCB 181 x 104, front face at Z = **-3.80**, bare FR4 rear face at Z = **-5.40**.
  - Deepest part Z = **-10.92** (the USB-C shell, and the HY2.0 headers reach -10.40).
  - The PCB is **not centred on the glass**: its centre sits 0.29 mm above it.
  - Four 3.2 mm holes on a 174 x 97 grid at x = +/-87. **Unused now** -- the case has no
    fasteners.
  - **Their STEP has the module and the PCB interpenetrating** -- they did not cut the
    board where the display sits -- so do not trust the module's 6.35 mm as a depth, and
    do not take a solid's bounding box for a face. The PCB solid's bounding box says
    -7.40, but that is one local protrusion at x -42..-32; the actual rear face is
    -5.40. `case.py` bears on faces found by scanning 1 mm columns, not on bounding
    boxes, for exactly this reason.
  - Their four corner spacers and three acrylic plates are their own enclosure and are
    filtered out by `load_board()`; this case replaces them.
  - **Three look-alike connector blocks**, and nothing but the tongue tells them apart:

    | | y | z | size | what |
    |---|---|---|---|---|
    | left, upper | -4.88..+4.06 | -8.60..-4.40 | 7.3 x 8.9 x 4.2 | **USB-C**, has a 4.6 x 6.7 x 0.7 tongue |
    | left, lower | -32.68..-24.68 | -10.92..-5.39 | 8.7 x 8.0 x 5.5 | battery socket, hollow |
    | bottom | -51.53..-42.83 | -10.92..-5.39 | 8.0 x 8.7 x 5.5 | unused here |

    The battery socket is the *bigger* of the two on the left, so size is no guide.

## Hardware facts: Waveshare 7B (env waveshare) (github.com/waveshareteam/ESP32-S3-Touch-LCD-7B)
- RGB pins, 30 MHz pclk, porches: see `config.h`. I2C SDA 8 / SCL 9. GT911 at 0x5D
  (reset with INT low). Touch INT on GPIO 4.
- **IO expander is a CH32V003 at 0x24** (not the CH422G of the older 7"):
  - registers: mode 0x02, output 0x03, input 0x04, PWM 0x05, ADC 0x06;
  - output bits: 1 = touch reset, 2 = backlight enable, 3 = LCD reset, 4 = SD CS,
    5 = USB/CAN select (we set 0 = USB);
  - **backlight PWM is inverted** (0 = full brightness), capped at 97 so it never goes
    fully dark.
- SD card: SDMMC 1-bit, CLK 12 / CMD 11 / D0 13; drive the expander's SD CS high first.
- Mechanical (from the STEP model; tray-local coords, X right, Y up, Z toward the
  viewer, glass front at Z = 0):
  - glass 192.96 × 110.76 mm, R7.88, 1.0 mm thick;
  - M3 frame tabs at X ∈ {−64.59, 61.61}, Y ∈ {−33.81, 31.85}, Z = −8.5;
  - the deepest part is at Z = −18.4;
  - USB-C ports on the board's right edge, opening toward +X (hence the 90° cable);
  - HY2.0 headers on the left; SD slot at the top edge of the board.
- "Up" was inferred from the product photo: the thinner black border (11.00 mm) is the
  top. **Unverified on hardware.** If the image or touch is upside down, fix it in
  `config.h`/`board.cpp`, and in `case.py` mirror `TABS` X.

## Versioning (user's rule, 2026-12-06)

**Always increment `FW_VERSION` when the firmware changes. Every image that leaves this
machine gets its own number** -- flashed over USB, handed over as a file, or pushed by
OTA. A fourth component is fine for a trivial build: 1.4.1.1 is better than shipping
1.4.1 twice.

It is one line in `firmware/platformio.ini`, and `FW_BUILD` on the line below it is the
release date, bumped at the same time. The web page's update card and the Overview both
print the pair, and the maintenance screen prints the version, so this is how anyone
tells what a unit is running.

Why the user asked: 1.4.0 was built and handed over twice on 2026-12-06 with different
contents (sha256 `43b3299...` then `678fc13...`), which made "is this the build I already
uploaded?" unanswerable from the station. Recorded as `docs/decisions.md` D-015.

**And it happened again the next day**, to 1.5.0, which also left this machine twice
(`986c0ac...`, then `e4ce680...` after a one-line fix to a tooltip). The lesson is narrower
than "bump the version": a build only leaves as a file in `~/Downloads`, so **bump before
copying it there, every time, however small the change** -- not when the work feels
finished. Neither 1.5.0 nor 1.5.1 was ever flashed; 1.6.0 is the first image after 1.4.1
that the station will see.

## Build / test commands

```bash
# Firmware (pioarduino platform = Arduino-ESP32 3.3.x / IDF 5.5)
cd firmware && pio run                  # build the product (CrowPanel)
pio run -t upload && pio device monitor # flash over USB
pio run -e waveshare                    # the 1024x600 board, still supported
pio run -e station_ota -t upload        # OTA over the VPN (set host + password first)
pio run -e waveshare                    # and its own _ota variant

# The SD card, which must match the build
tools/gen_assets.sh                     # regenerate fonts/icons/logo, then the manifest
tools/sdcard.sh /media/you/CARD         # write it; --check verifies without writing

# Host tests
cd firmware/test
g++ -std=c++17 -O2 -I../src test_pain.cpp ../src/pain.cpp -o /tmp/tp && /tmp/tp
g++ -std=c++17 -O2 -I../src test_trends.cpp ../src/trends.cpp ../src/pain.cpp -o /tmp/tt && /tmp/tt

# Render the device screens to PNG (needs one `pio run` first, for LVGL sources)
firmware/test/host/build.sh             # writes firmware/test/host/out/*.png

# Web UI against synthetic data
python3 firmware/test/web/check_page.py         # static checks; no Node needed
python3 firmware/test/web/mock_server.py 8765   # open http://localhost:8765
python3 firmware/test/web/shoot.py http://127.0.0.1:8765/ /tmp/shots   # Playwright screenshots

# Case
cd case && pip install cadquery && python3 case.py [--check path/to/CrowPanel_7.0.stp]
# CadQuery needs Python <= 3.13 (no OCP wheels for 3.14); this machine uses ~/.venvs/cq.
# The STEP is in Elecrow's repo under "3D file/".
python3 render_preview.py               # preview PNGs (trimesh + matplotlib)

# Analysis on exported CSVs
python3 tools/analyze.py pain.csv pressure.csv --utc-offset -7 --plot chart.png
```

## Gotchas already hit (don't repeat them)
- **Arduino defines `RISING`/`FALLING` as macros.** Don't use them as identifiers
  (colours are `FALL_C`/`RISE_C`).
- LVGL 8 has no `margin` styles. Use pad_row/pad_column or a spacer box.
- LVGL 8 `lv_coord_t` values above 8191 are special. The chart encodes pressure as
  (inHg − 28) × 1000.
- `lv_chart_get_point_pos_by_id` includes the chart padding, and so do child positions:
  subtract the padding once.
- Fonts are `const`. To add a symbol fallback, copy the font struct (see the keyboard
  font in ui_setup.cpp).
- `lv_spinner` needs `LV_USE_ARC 1`.
- Don't set `lib_ldf_mode = deep+`: the Network library then isn't found on
  Arduino 3.x.
- Duplicate HTML ids in web_page.h break tab switching (Overview's `#tr` vs the Trends
  section). The section id is `trends`.
- `git clone` of a bundle with no HEAD gives an empty checkout. Use `-b main`.
- In the host-renderer Arduino shim, min/max must return by value (not a reference).
- **Open-Meteo's forecast endpoint answers with `Transfer-Encoding: chunked`**, and
  HTTPClient's `getStream()` hands back the raw socket, so chunk-size lines reach
  ArduinoJson and it fails with `InvalidInput`. `http.useHTTP10(true)` drops chunked
  encoding and keeps the body streamable. The geocoding endpoint sends a Content-Length,
  so it always worked -- which is why location search succeeded while the dashboard
  stayed empty. Found on hardware 2026-11-07; it would have failed on the 7B too.
- **Elecrow's STEP has three connector blocks that look alike**, and the biggest one on
  the left edge is the battery socket, not USB-C. The only thing that distinguishes the
  USB-C receptacle in their model is the 4.6 x 6.7 x 0.7 tongue inside it. Picking by
  size or by "it must be the obvious one" cost a 6 hour print on 2026-12-05.
- **`ESP_ERR_INVALID_STATE` (259) out of the Arduino I2C HAL is a NACK**, i.e. nobody
  answered. It is not a driver bug and not a repeated-start problem -- see the first
  flash notes above for the line of IDF that produces it. `board::begin()` scans the bus
  at boot and prints the addresses that answered; read that line before theorising.
- **`esptool verify_flash 0x0 firmware.factory.bin` always fails on a board that has
  run.** The merged factory image is 0xFF across the gaps between its four sections, and
  two of those gaps are real partitions: `nvs` at 0x9000 and `otadata` at 0xE000, which
  the firmware writes itself (settings, and marking the OTA slot valid after 60 s). A
  board flashed perfectly reports ~2,100 differing bytes there. Only the app region
  matters: check that `--diff` lists nothing at or above **0x10000**. Confirmed
  2026-12-05 while chasing whether the board was really flashed -- it was.
- **Never timestamp anything, or compute an age, before NTP has landed.** `time()` starts
  at the epoch on an ESP32, so a forecast stamped then and compared against a real clock
  later reads as **"Offline 20793 days"** -- which is what the station displayed on
  2026-12-05, running across the pressure value beside it. `weather.cpp` now leaves
  `fetched` at 0 when the clock is not real and the UI shows no age for an unknown fetch
  time. The one definition is `timing::CLOCK_SANE_S` in `config.h`; `net.cpp` already had
  this guard for sensor logging and now shares the constant. Any new "x ago" display
  needs the same two checks: is *now* real, and is the *stored* time real.
- **The three big fonts carry no letters.** `gen_fonts.sh` subsets `atk_b131`, `atk_b50`
  and `atk_b38` to digits (plus a hyphen, period, degree sign) because their jobs are the
  temperature, the pressure value and the pain numerals. Draw a word in any of them and
  every letter is a missing-glyph box. `atk_b31` is the largest face with full ASCII. The
  boot wordmark hit this and is now artwork (`tools/gen_wordmark.py`), which is what a
  logo should be anyway. Check the coverage before using a big font for text: parse the
  `cmap` table of the `.font` file rather than trusting the generator script.
- **Anything the boot screen or the fault screen draws needs a host render to be
  checked.** Until 2026-12-05 `test/host/build.sh` did not compile `ui_boot.cpp` and
  `render.cpp` never called `show_boot()`, so the boot screen had never been drawn by any
  check -- which is how a wordmark made entirely of boxes survived to the first hardware
  boot. It now writes `out/0_boot.png` every run. `ui_fault.cpp` still has no render.
- **Never flash `firmware.factory.bin` at 0x0 to update a station in service.** The
  merged factory image is contiguous from 0x0 to about 0x1B75D0, and `nvs` sits at
  0x9000..0xE000 *inside* that span as 0xFF padding -- so writing it wipes Wi-Fi, the
  location and the maintenance password and drops the unit back into the first-time
  wizard. It cost the user their setup on 2026-12-05. Use `tools/flash.sh` (app only, at
  0x10000) or `pio run -t upload`, which writes the four images at their separate offsets
  and never touches 0x9000. `tools/flash.sh --factory` is the deliberate clean install
  and asks for confirmation. Logged data is never at risk either way: it lives on the
  card, and the image ends well below `spiffs` at 0x3D0000.
- **Do not format an SD card through udisks on this machine.**
  `org.freedesktop.UDisks2.Block.Format` dies with `Error synchronizing after initial
  wipe: Timed out waiting for object` -- for a `dos` partition table and for a plain
  `vfat` filesystem alike, so it fails at the wipe step before writing anything -- and
  leaves a phantom partition node that survives physically reinserting the card. That
  looks exactly like a card which reports writes as successful without storing them, and
  on 2026-12-05 it cost an hour chasing a counterfeit-card theory about a perfectly good
  card. Partition and format it with `sfdisk` + `mkfs.vfat` under sudo, or in whatever
  GUI tool is to hand, then let udisks only mount it.
- **PlatformIO Core 6.2.0.post1 cannot install the pioarduino platform.** pio's own
  semver parser reads `6.2.0.post1` as `6.2.0-post.1`, which is a *pre-release* of
  6.2.0 and therefore fails the platform's `engines: platformio >=6.2.0`. It also
  uninstalls the working platform on the way to failing. Fix:
  `~/.platformio/penv/bin/pip install "platformio==6.2.0"`.
- **`esp_app_get_description()` does not describe *your* build on Arduino-ESP32.** The
  app descriptor at offset 0x20 of `firmware.bin` reads
  `project_name "arduino-lib-builder"`, `version "6671d0b"`, `date "Sep 16 2026"` -- it
  is stamped when Espressif built the prebuilt core libraries, not when you linked. Used
  as a build date it displays a confident lie. `FW_BUILD` in `platformio.ini` carries the
  release date instead, bumped with `FW_VERSION`. `__DATE__` is no better: an incremental
  build need not recompile the file holding it. `$UNIX_TIME` in a build flag does work
  but changes every second, so every build becomes a full rebuild. Found by parsing the
  binary rather than trusting the call.
- **`firmware/test/web/mock_server.py` and `shoot.py` need Node**, because Playwright's
  driver is a Node process, and Node is not installed on this machine (the same reason
  `lv_font_conv` is unavailable, D-010). The mock server itself runs fine and serves the
  real `web_page.h`, so the page can be checked by fetching it and asserting on the
  markup and on `/api/status`; the page's own JavaScript cannot be executed here.
  `check_page.py` is what there is instead: unique ids, every `$('#x')` resolving, nav
  tabs matching sections, bracket balance in the script, and every `/api` and `/export`
  path the page uses being routed in `web.cpp`. It has caught a deliberately broken
  brace; it cannot catch a type error or a wrong value.
- The PlatformIO registry was blocked in the original sandbox, so libraries come from
  GitHub URLs in platformio.ini (LVGL v8.3.11, ArduinoJson v7.4.2). That works anywhere.

## Open items / ideas not done
- [ ] First hardware bring-up (README §6 checklist): orientation, touch mapping,
      backlight PWM direction, SD mount, BME280 address, the GT911 address sequence.
      Asset loading is now part of this: `lv_font_load` off the card into PSRAM has
      only been exercised on the host renderer, never on the device.
- [ ] Confirm which HY2.0 header is I2C on the real board; label it in the README.
- [ ] Maybe: the trend reacts slowly to a quick burst of high scores, because a burst
      counts as one vote by design. Revisit with real data (parameters are adjustable
      in the web Settings).
- [ ] Maybe: a snap-on rear cover for the back openings.
- [ ] The sensor bay is open at the top, so some of the air it sees has been past the
      electronics: `OPEN.md` Q-004. Check the logged temperature against a thermometer.
- [ ] The revised body (USB-C window, no pocket) has not been printed. The first body
      was, and fitted; only those two features changed.
- [ ] The web server is synchronous. Long `/api/correlation` ranges (a year) may block
      the net task for a second or two; fine, but watch the WDT if ranges grow.
