# Old Man Weather

A 7" tabletop weather display built for an elderly user. It needs no menus and only one
gesture: tap a number.

![Main screen](docs/1_main.png)

## Summary

- **Big, readable weather.** Current conditions and a 3-day forecast from Open-Meteo
  (free, no API key), in large Atkinson Hyperlegible type on a light, high-contrast screen.
- **Barometric pressure history.** A BME280 sensor logs pressure every 10 minutes, shown
  as a 3-day graph with a rising or falling trend, on the same time axis as the pain
  trend below it.
- **One-tap pain logging.** Five always-visible buttons, blue (1 = least) to red
  (5 = worst). A tap logs the score and shows a check mark for a second. There are no
  screens to get lost in.
- **Forgiving statistics.** Mis-taps, bursts of repeated taps and irregular use are
  handled in the analysis, not by the user. The screen shows a smoothed pain trend under
  the pressure graph, and the web page correlates pain with pressure changes.
- **Long-term trends on the web page.** View 2 days up to a year or the whole history. Pick
  a custom range or drag across a chart to zoom. You get daily pressure ranges and
  falls, daily pain with a 7-day average, pain against pressure falls, how many hours
  later pain follows, pain by time of day, and month-by-month summaries.
- **Hands-off maintenance.** A password-protected web page, over-the-air updates with
  automatic rollback, a fallback hotspot if Wi-Fi is lost, and dimming at sunset.
- **Printable case.** A tabletop stand at an 18° tilt holds the glass flush with the front,
  with a ballast well and a vented sensor bay in the base. Two printed parts and **no
  screws**: the display is lowered in from the top and a retainer drops in behind it.

| Tap feedback | First-time setup | Maintenance (hold the date 10 s) |
|---|---|---|
| ![Tap feedback](docs/2_main_tap_feedback.png) | ![Wi-Fi setup](docs/5_setup_wifi_password.png) | ![Maintenance](docs/6_maintenance.png) |

| Case, front | Case, side | Case, back |
|---|---|---|
| ![Case front](docs/preview_front.png) | ![Case side](docs/preview_side.png) | ![Case back](docs/preview_back.png) |

| Open at the top: the board drops in here | The retainer that holds it, as printed |
|---|---|
| ![Case, retainer out](docs/preview_open.png) | ![Retainer](docs/preview_retainer.png) |

| Web page: a year of trends | Zoomed in, with hover readout |
|---|---|
| ![Trends, one year](docs/web_trends_year.png) | ![Trends, zoomed](docs/web_trends_zoom.png) |

The screenshots are rendered on a PC from the real firmware UI code, using sample data
(see `firmware/test/host`).

**Hardware:** Elecrow CrowPanel ESP32 HMI 7.0" (800x480), a BME280, a microSD card and a
USB-C power supply. The parts list is in section 1 below. The card is **required**: the
fonts and artwork live on it, not in the firmware. See `docs/SDCARD.md`.

## Repository layout

```
firmware/   PlatformIO project (Arduino-ESP32 3.3 + LVGL 8.3)
case/       Parametric CadQuery case: one-piece body + retainer (STL/STEP in case/out)
tools/      analyze.py (re-run the analysis on a PC), font/icon/logo generators,
            gen_assets.sh and sdcard.sh (write the SD card)
docs/       Screenshots rendered from the real UI code, case previews, the bring-up
            rig, what goes on the SD card, and the flash budget
```

Status: the firmware compiles and its analysis code passes unit tests; the screens were
rendered on a PC from the real UI code (see `docs/`); the case was checked for
collisions against Elecrow's STEP model. The firmware has also been run on real
ESP32-S3 hardware, on a smaller bring-up board (see `docs/TEST_RIG.md`), which is what
caught two faults the off-device checks had all passed over.

**It has not run on the CrowPanel itself.** The pins, panel timing, touch reset
sequence and card wiring all come from Elecrow's own example code and their STEP model,
but nothing about this panel, its touch controller, the SD slot or the BME280 is
verified on hardware. The checklist under "First power-on" covers what to check.

This board has only 4 MB of flash, against the 16 MB the project was designed around.
The fonts and artwork are therefore read off the microSD card rather than compiled in,
which leaves room for two app slots -- so over-the-air updates with automatic rollback
do work. `docs/SDCARD.md` and `docs/FLASH_BUDGET.md` cover both halves of that.

---

## 1. Parts

Sizes are imperial, with the metric original in parentheses. Layer heights stay metric,
because they are typed straight into the slicer. **The case needs no fasteners** -- no
screws, nuts or inserts of any kind.

| Part | Notes |
|---|---|
| **Elecrow CrowPanel ESP32 HMI 7.0"** (module DIS08070H) | 800x480, capacitive touch, ESP32-S3-WROOM-1-N4R8. Sold with an acrylic case, which this design replaces. |
| BME280 breakout, 3.3 V, I2C | A BMP280 also works (pressure only). |
| microSD card, 8-32 GB, FAT32 | **Required.** It holds the fonts and artwork as well as the logs -- without it the station boots and answers on the network, but the screen only shows a diagnostic. Not exFAT. See `docs/SDCARD.md`. |
| **90-degree (right-angle) USB-C cable**, 6 ft (2 m), plus a 5 V 2 A USB adapter | The USB-C port faces sideways out of the **left** edge inside the case, so a straight plug won't fit. |
| 4 x 3/8 in (10 mm) self-adhesive rubber feet | Stop it sliding when tapped. |
| Ballast: about 5-9 oz (150-250 g) of steel washers, coins or fishing weights | Goes in the **right-hand** compartment of the well in the rear of the base. The small left-hand one is the sensor bay. |
| Female-female jumper wires, about 6 in (15 cm) | To extend the board's HY2.0-to-DuPont cable to wherever the sensor sits. |

## 2. Wiring

BME280 to the board's **I2C** HY2.0 header. On this board the HY2.0 headers are along
the **top** edge, and the I2C one is the middle of the three:

| Board I2C | BME280 | |
|---|---|---|
| 3V3 | VIN / VCC | check the header is 3.3 V, not 5 V |
| GND | GND | |
| SDA (GPIO 19) | SDA | |
| SCL (GPIO 20) | SCL | |
| 3V3 | **CSB** | selects I2C instead of SPI |
| GND | **SDO** | sets the address to 0x76 |

**Six-pin breakouts have two extra pins and the I2C header has nowhere to put them.**
`CSB` and `SDO` are not bus signals, they are straps on the sensor:

- **CSB** (chip select, active low) chooses the interface. Held high the sensor speaks
  I2C; pulled low it speaks SPI. Most breakouts pull it high on board, so leaving it
  unconnected usually works -- but not all do, and a floating CSB is a sensor that
  sometimes does not answer. Tie it to 3V3 and the question goes away.
- **SDO** picks the address: low is 0x76, high is 0x77. The firmware probes both
  (`sensor.cpp` tries 0x76 then 0x77), so either is fine -- but **do not leave it
  floating**, or the address is undefined. Tie it to GND.

Both extra wires go to the 3V3 and GND pins you are already using, so you need two
spare female-female jumpers rather than a different header.

The GT911 touch controller (0x5D) and the PCA9557 reset expander (0x18) share this bus.

**Confirming it worked:** `board::begin()` scans the bus at every boot and prints what
answered, so the serial log settles it without any guesswork:

```
i2c: 3 device(s) answered: 0x18 0x76 0x5D
```

Two devices (`0x18 0x5D`) means the sensor is not talking: check CSB, then the 3V3 rail,
then that you are on the I2C header and not a UART one.

## 3. Build and flash

```bash
pip install platformio
cd firmware
pio run                      # build the station firmware
cd .. && tools/flash.sh      # update over USB, KEEPING Wi-Fi and location
tools/flash.sh --factory     # first flash, or a deliberate clean install
cd firmware && pio device monitor   # serial log, 115200
cd .. && tools/sdcard.sh /media/you/CARD   # write the card for this build
```

The card has to match the build: the firmware checks the size and CRC32 of every asset
and puts up a diagnostic rather than drawing with the wrong one. `firmware/assets` is
committed, so writing a card needs nothing but `tools/sdcard.sh` -- Node, Pillow and
the Atkinson TTFs are only needed to *change* the assets (`tools/gen_assets.sh`).

`pio run` with no `-e` builds the product target (`station`, the CrowPanel). The others
are `station_ota` (the same image, pushed over the VPN), `waveshare` and
`waveshare_ota` (the ESP32-S3-Touch-LCD-7B this project was originally designed for,
which still builds), and `tdisplay` (a bring-up board, not a product target -- see
section 9).

**Updating later is over the air.** Upload `.pio/build/station/firmware.bin` from the
web page, or `pio run -e station_ota -t upload` with the hostname and maintenance
password set in `platformio.ini`. A new image goes into the spare app slot and is kept
on probation for its first minute; if it crashes in that time the bootloader returns to
the one that was running. The app is 1.71 MB of a 1.97 MB slot, so there is room --
`docs/FLASH_BUDGET.md` says where it went and what is left.

Changing the fonts or artwork means the card has to be rewritten at the same time, and
the unit has to be reachable in person to do it. An ordinary code change does not.

## 4. Print the case

**Two files, and only two:** `case/out/body.stl` and `case/out/retainer.stl` (with
`.step` beside each). The only other geometry, which the preview pictures are drawn
from, lives in `case/out/views/` and should never reach a slicer. Nothing fastens the
two parts together. Edit the parameters at the top of `case/case.py`
(tilt, wall, clearance) and re-run `python3 case.py` to regenerate them.

| Part | Size | Orientation | Notes |
|---|---|---|---|
| body | 7.5 x 4.5 x 4.8 in (191.7 x 115 x 120.9 mm) | Base down, as exported | No supports. 0.2 mm layers, 4 walls, 20 % infill. |
| retainer | 7.3 x 4.3 x 0.6 in (186.1 x 109.1 x 15 mm) | Flat, as exported (ribs up) | No supports. 4 walls, 20 % infill. |

Both are exported already sitting the right way up, so **do not let the slicer
auto-orient them**.

### Printing from an SD card (Bambu X1C)

An STL on the card will not print: the printer has no slicer in it and its file browser
only lists sliced files. Slicing happens on the PC either way -- what the card avoids is
sending the job through a Bambu account.

1. Open **both** STLs on one plate in Bambu Studio or OrcaSlicer (see below). **You do
   not have to sign in**, and the printer does not have to be bound to this computer:
   pick the X1 Carbon profile, your nozzle (0.4 mm) and your filament by hand, then
   slice.
2. **Export plate sliced file** -- a `.gcode.3mf` -- straight onto the microSD card.
   (The "Print" button is the one that needs the account. This is not it.)
   Both parts came off an X1 Carbon on 2026-12-05 at these settings, so they are known
   to print; the body has changed twice since (`docs/decisions.md` D-002, D-003).
3. Put the card in the printer, and pick the file from the touchscreen's SD tab.

**Put both parts on one plate.** Add `retainer.stl` to the same plate as the body,
side by side front-to-back: 7.5 x 8.8 in (191.7 x 224.1 mm) of the 10 x 10 in
(256 x 256 mm) bed, with 1.25 in (32 mm) to spare. Use Auto arrange so it keeps clear
of the plate's excluded corner, then check it has not reoriented either part.

Two parts on one plate costs almost no extra time here, and it is *safer* than two jobs,
not riskier. The retainer is only 0.6 in (15 mm) tall: at 0.2 mm layers it is finished
and intact at layer 75 of the body's 604. After that the body prints on alone. So a
failure in the body's last 88 % of height costs you only the body, and you never have to
be at the printer to start a second job.

**Filament and time for the pair**, computed from the meshes (4 walls, 0.42 mm
extrusion width, 0.2 mm layers, 20 % infill -- not from a slicer, so treat it as a
sanity check on what the slicer tells you):

| | body | retainer | plate |
|---|---|---|---|
| Solid part | 284 cm3 | 56 cm3 | 340 cm3 |
| Extruded | 153 cm3 | 32 cm3 | **186 cm3 = about 8 oz (230 g)** |
| Layers at 0.2 mm | 604 | 75 | 604 |
| Extrusion path | 1.8 km | 0.4 km | 2.2 km |

On an X1C at 0.2 mm Standard that works out at **5 to 7 hours**. Check the slicer's own
number before you commit to an unattended run: much over 9 hours means something is
different -- supports switched on, or a finer layer height than you meant. If you do
need to claw time back, the levers in order of effect are 0.28 mm layers, 3 walls, 15 %
infill; nothing here is threaded or loaded (the retainer holds back about 1 N), so all
three are safe on this case.

Start with **more than 10 oz (300 g)** on the spool. A runout 5 hours into the body is
the one failure that wastes the whole window.

PETG or PLA both work. The glass sits flush on a 1/8 in (3 mm) ledge with 0.014 in
(0.35 mm) clearance. If your printer runs tight, increase `CLEAR` in `case.py`: the
board has to slide down a track, and the track is the same 0.35 mm.

## 5. Assembly

Nothing is screwed, glued or snapped. The board is lowered into the open top of the
body, and the retainer drops in behind it and holds it there.

1. **Put the SD card in first.** It inserts from the **bottom** edge of the board, and
   once the board is in the case the card cannot be reached or removed -- see the note
   below. Write it with `tools/sdcard.sh` before you start.
2. Plug the right-angle USB-C cable into the board's **left-hand** port, angled toward
   the back, and the HY2.0 cable into the I2C header on the top edge. The USB-C port is
   the **upper** of the two sockets on that edge, level with the middle of the screen;
   the lower one, about 1 in (28 mm) down, is the battery socket and the case does not
   open onto it.
3. Lower the display into the open top of the body, glass forward, and feed both cables
   out through the openings in the back as it goes down. It travels down a track: two
   ribs behind the bezel bear on the front of the PCB, outboard of the display module.
   It stops on the cavity floor. Expect to work the cables and the board at the same
   time -- it is a close fit, and the board goes in before the cables have anywhere to
   sit.
4. Drop the retainer in behind the board, ribs facing the board. Its edges run in the
   grooves in the side walls; push it down until its top flange is flush with the top
   face of the case, where it becomes the top strip of the bezel. Its four ribs now
   press the back of the PCB, and its flange caps the board so it cannot lift out.
5. Fix the BME280 in the **sensor bay**: the small left-hand compartment of the well in
   the rear of the base, 1.1 x 1.6 in (27 x 40 mm), with five vent slots out through the
   back. A dab of hot glue on the edge of the breakout, **not** over the sensor itself.
   Drop its wires in over the open top and run them up to the I2C header. The bay vents
   straight to room air rather than to the inside of the case, which is the point: it
   keeps the sensor out of the air the electronics have warmed.
6. Fill the **ballast** compartment -- the big right-hand one -- cover it with tape, and
   stick on the rubber feet. Don't tape over the sensor bay. Run the USB cable out
   through the notch in the back wall.

Gravity does the work: the case leans back 18 degrees, so the display's weight presses
it onto the retainer's ribs and down onto the cavity floor. The retainer is held in by
nothing but its own weight, and its flange finishes flush with the top face, so there is
nothing to grip: to take the case apart, lay it face down on a towel and the retainer
comes straight out (a finger through one of the back openings will start it). For the
same reason, don't carry the case upside down.

**The microSD card is not serviceable.** The base plate runs across the bottom of the
board, so the card cannot be withdrawn with the board in the case; the board has to come
out, which means lifting the retainer and the display back out of the body. That was a
deliberate choice (2026-12-04): the card only ever changes when the assets change, and
that needs a reflash in person anyway.

## 6. First power-on (checklist)

On first boot it shows **Connect to Wi-Fi**. The steps are: pick the network and type
its password, search for the location by city or ZIP, then set a **maintenance
password** (8+ characters). The final screen shows the web address.

The code has not run on real hardware yet, so check these the first time:

- [ ] The boot screen appears at all. If instead you get **Memory card problem**, the
      card is missing, not FAT32, or was written for a different build -- the message
      names the file. Re-run `tools/sdcard.sh`. Nothing else below will work until this
      does, because the screens have no fonts without it.
- [ ] Picture is right-side up and the colours look right (blue pressure line, red pain line).
- [ ] Touch lands where you tap (tap "1" and the "1" button shows a check mark).
- [ ] The date, time and forecast match your phone.
- [ ] The web page loads at `http://<name>.local` or the IP, user `admin`, and its
      Overview shows **Screen assets: ok**.
- [ ] After 10 minutes, the web page Overview shows the sensor (BME280) with a recent reading.
- [ ] Brightness drops after sunset.
- [ ] Holding the date at the top for 10 seconds opens Maintenance, and it closes itself after 3 minutes.

If the picture or touch is mirrored or upside down, the panel timing and pins are in
`firmware/src/config.h` and the touch mapping is in `gt911.cpp`.
If the board will not go down the track, check it against `case/case.py --check` rather
than filing anything: the ribs bear on measured bare patches of the PCB, and a board
rotated 180 degrees relative to Elecrow's model would put connectors where those patches
are. `CLEAR` (0.35 mm) is the slack in the track if your printer runs tight.

## 7. Day-to-day maintenance (remote)

The web page (user `admin`, maintenance password) has seven tabs:

- **Overview**: weather and sensor status, storage, memory, and touch statistics (accepted taps vs. filtered glitches and palm touches).
- **Trends**: any range from 2 days to the whole history (presets, a custom date range,
  back/forward buttons, or drag across a chart to zoom; double-click zooms out).
  - Ranges up to about 2 weeks show the detail: the pressure line, the pain trend line,
    and every tap (faded dots are taps judged likely mis-taps).
  - Longer ranges switch to daily summaries: the daily pressure low-high band and
    average, each day's pain with a 7-day average, and the largest 24-hour pressure fall
    each day.
  - A summary for the range: average pain, days logged, pressure range, the number of
    "big fall" days (threshold adjustable), and pain on and after big-fall days compared
    with other days.
  - Pain against pressure fall (one dot per day, same day or the day before), with a
    best-fit line and a plain-language strength rating.
  - How many hours after a 3, 12 or 24 h pressure change pain tends to follow (0-48 h).
  - Pain by time of day, a month-by-month table, and daily values downloadable for
    the selected range.
- **Screen**: a picture of what is on the station's screen right now, taken from the panel
  itself, so it shows whatever is showing -- the main screen, the boot screen, or a fault
  message. Full size, half or quarter (1.1 MB, 288 KB, 72 KB -- half is readable and the
  default), with an optional auto-refresh. Use this before asking anyone in the house to
  describe what they see.
- **Status**: how the station has been, over 24 hours, 2 days, a week or a month.
  - **Powered** -- green where it was running, red where it was not. The station writes a
    heartbeat every 5 minutes, so a gap is the only record of a power cut there is, and a
    tick on the top edge is a restart.
  - **Wi-Fi connected**, on the same timeline, so "on but offline" looks different from
    "off".
  - Wi-Fi signal and lowest free memory, and tiles for the share of the range it was
    running and online, restarts, and the memory low-water marks.
- **Log**: what the station has done and what went wrong -- restarts with the reason, Wi-Fi
  coming and going, every weather fetch and its error text, pain taps, firmware uploads,
  and who opened this page or got the password wrong. Newest first, with a "Problems only"
  filter and a CSV download. It is kept on the card and trimmed when it gets large, so it
  is a recent record rather than a permanent one.
- **Settings**: device name, location, brightness, Wi-Fi, password, and analysis parameters.
- **Data & updates**: CSV downloads, firmware upload, restart. An upload goes into the
  spare app slot and rolls itself back if it crashes in its first minute.

One limit worth knowing: an update that changes the fonts or artwork also needs the SD
card rewritten, which cannot be done remotely. Ordinary code changes can.

If Wi-Fi is lost for 30 minutes, the station also starts its own hotspot (named after
the device, password = maintenance password). Someone on site can then reach the web
page at `http://192.168.4.1`. Meanwhile the screen keeps showing the last forecast with an
"Offline" note.

For more units, give each its own device name (it becomes its network name) and
location. Everything else is per-unit and independent.

## 8. How the pain analysis works

Raw taps are never edited. Every time the station draws the trend, it recomputes it
from all the raw taps:

1. Taps in a quick burst (within 1.5 h) share one vote, so 57 taps don't outweigh one.
2. A smooth trend is fitted through the taps (locally weighted, ±12 h).
3. A tap far from that trend is down-weighted, but only to the extent that nearby
   taps contradict it. "2, 2, 5" → the 5 gets near-zero weight. "5, 5, 5" → real.
   A lone tap on a quiet day keeps full weight, so occasional use isn't penalised.
4. The daily value is the average of the trend over the day, so every day counts once.

The one built-in trade-off: a genuine one-off spike that never repeats looks the same as
a mis-tap. `tools/analyze.py` reproduces this analysis exactly (verified to match the
device code) and accepts different parameters if you want to explore.

```bash
python3 tools/analyze.py pain.csv pressure.csv --utc-offset -7 --plot chart.png
```

## 9. Developer notes

- `firmware/test/test_pain.cpp`: analysis unit tests (`g++ -std=c++17 -I../src test_pain.cpp ../src/pain.cpp && ./a.out`).
- `firmware/test/test_trends.cpp`: tests for the long-term aggregates (same build line, add `../src/trends.cpp`).
- `firmware/test/web/mock_server.py`: serves the real web page with 14 months of synthetic data (`python3 mock_server.py`, then open http://localhost:8765). `shoot.py` takes Playwright screenshots of it.
- `firmware/test/host/build.sh`: renders the real screens to PNG on a PC (after one `pio run`), for checking layout changes without hardware. It loads the fonts and artwork from `firmware/assets` through the firmware's own loader, and pins every font's line height, so a card written at the wrong sizes fails here rather than on the glass.
- **Bring-up rig** (`pio run -e tdisplay -t upload`): runs this firmware on a LilyGO T-Display-S3, so it can be exercised on real silicon. It is not a product target and cannot become one: its board layer and serial console are excluded from every other environment and guarded by `#ifdef BOARD_TDISPLAY_S3`, and no production file branches on that macro. It now costs the station firmware nothing at all: the board API it shares, `board::mount_sd()` and friends, is API production needed anyway. See `docs/TEST_RIG.md`.
- Fonts: Atkinson Hyperlegible (Braille Institute, SIL OFL), regenerated with `tools/gen_fonts.sh`; weather icons with `tools/gen_icons.py`; the boot logo with `tools/gen_logo.py`; the web interface's
  browser-tab icon with `tools/gen_favicon.py`, which reuses the boot mark so the two cannot drift.
  `tools/gen_assets.sh` runs all of those and then `tools/gen_manifest.py`, which must come last.
  Everything but the favicon ends up on the SD card rather than in the firmware -- `docs/SDCARD.md`.
- Board details (RGB pins, 15 MHz panel timing, GT911 at 0x5D, PCA9557 reset expander at 0x18, SPI card slot) come from Elecrow's V3.0 example: github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480. The Waveshare equivalents, kept for `env:waveshare`, come from github.com/waveshareteam/ESP32-S3-Touch-LCD-7B.
- Weather and geocoding come from Open-Meteo (free, no key). HTTPS certificates aren't pinned, because the data is public and pinning breaks when certificates rotate.
