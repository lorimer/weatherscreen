# Decisions

Settled decisions for the weatherscreen topic, newest first. "Settled" means the user
chose it, stated it as a constraint, or it has been applied.

This file starts on 2026-12-05. The design record from before it is in `CLAUDE.md`,
which keeps the narrative of how the firmware, the board change and the case got to
where they are; it has not been back-filled into numbered decisions here.

## D-021 The Screen view: the panel's frame buffer as a BMP (2026-12-07, v1.6.0)

The user asked for "a new tab on the admin interface that shows me exactly what is on the
screen. This is helpful for remote administration." Built as `/screen.bmp` plus a Screen
tab.

**It is the frame buffer, not a re-render.** `board::frame_buffer()` returns the RGB panel's
own buffer (`esp_lcd_rgb_panel_get_frame_buffer`, one full 800x480 buffer in PSRAM,
`num_fbs = 1` since the first bring-up). So it is literally the pixels on the glass: the
boot screen, the card-fault screen and the maintenance screens all appear without any of
them knowing about this feature, and a flipped unit comes out the right way up because
`flush_cb()` already rotated into that buffer. Re-rendering the UI into an off-screen
canvas would have been a second implementation that could disagree with the first, which
is the whole failure mode this view exists to catch.

**24-bit BMP.** There is no JPEG encoder on an ESP32-S3 and none in the Arduino core, and
a PNG with stored (uncompressed) deflate blocks would be *larger* than a BMP. So the
choice was BMP or adding an encoder, and the sizes are liveable: 1.1 MB full, 288 kB at
half, 72 kB at a quarter, with half the default. Only scales 1, 2 and 4 are accepted,
because those are the ones where the row is a multiple of 4 bytes at 24 bpp and so needs
no BMP padding (`static_assert` on `lcd::W % 16`). Shrinking box-averages the source
block rather than picking a pixel, so anti-aliased text stays readable.

**A snapshot under the LVGL lock, then stream.** The copy costs 768 kB of PSRAM for the
length of the request. Streaming straight from the frame buffer would have been cheaper
but the screen redraws during a transfer that takes seconds on a slow link, so the picture
could show something that was never on the glass. The row loop calls
`esp_task_wdt_reset()`: this runs inside the net task and a full-size image on a bad link
can outlast the 30 s watchdog.

**Confirmed on hardware 2026-12-07**, at half size and at full size
(`audit/2026-12-07-ota-1.6.0.md`). The full-size fetch is what mattered: 1.1 MB streamed
out of the net task without tripping the watchdog, so the `esp_task_wdt_reset()` above is
in the right place. Before that it had only been exercised against the mock server, which
serves the host renderer's `docs/1_main.png` re-encoded through the same BMP shape.

## D-020 The Health tab is called Status (2026-12-07)

The user's call: "where this measures health metrics, calling the tab 'health' is
misleading." They are right, and the reason is particular to this product -- it logs a
person's pain, so a tab called Health reads as *his* health rather than the station's.

Offered Station, Status, Uptime and Diagnostics; the user chose **Status**. The overlap
with Overview's device table is accepted: Overview answers "what is it doing now",
Status answers "what has it been doing".

The metrics keep the name: `/api/health`, `/health.csv` and `events::sample_health()` are
health metrics of the device and that is accurate. Only the label the user reads changed.

## D-019 Page-open events stay: they are the authentication record (2026-12-06)

Raised, acted on, and reversed inside ten minutes, so the reasoning is worth pinning
down before anyone cuts it again.

The user first said: "I don't need a log entry for every page access in the event log. If
I want that detail, an access log makes more sense. I mostly won't care." Then, on looking
at the log again: "looks like the page loads listed were just authentications. Those need
to stay. It was right."

**Final: keep it.** The line reads `auth  page opened from 192.168.1.9`, and what makes it
worth a line is not the page view -- it is that a correct password was sent. The page is
the only route a person opens directly; every other request on it is made by the page
itself, so this is one line per visit, not per request. With the wrong-password line beside
it, the two halves of the access record are both in the log, which is what makes "has
anyone been in here, and did anyone try" answerable at all.

What is **not** wanted, and is not built: a full access log of every request. That is a
different thing with a different retention and it would be the most common line in the
file. `OPEN.md` Q-015.

## D-018 How the log and the health dashboard are built (2026-12-06, v1.5.0)

The shape D-017 settled, now applied. The parts that are choices rather than mechanics:

**The log is a ring plus a file, and the two halves are split on purpose.**
`events::log()` takes a mutex and copies into a 120-slot ring, nothing more, so it is
safe to call from the UI core -- a pain tap records its event and draws its check mark
without ever waiting on an SD write. `events::flush()` is the only half that touches the
card and only the net task calls it. The pending count is atomic, so the flush call in
the net loop costs one load in the (almost always) case that there is nothing to write.

**The diagnostic files are the only files the firmware ever deletes from.** `pain.csv`
and `pressure.csv` are the user's data and are still append-only forever. `events.csv`
and `health.csv` are not data, they are diagnostics, and they would otherwise grow
without bound: each is capped at 256 kB on the card and rolls over to a single `.1`.
On the 128 kB LittleFS fallback they shrink to 8 kB each, so a cardless unit cannot
fill its filesystem with its own logs and leave the taps nowhere to go. The web page
says the log is "a recent record, not a permanent one".

**A health row every 5 minutes, and the row is the measurement.** About 10 kB a day.
`uptime_s` is in every row, which is what makes a restart exactly detectable -- uptime
going backwards -- rather than inferred from a gap.

**`/api/health` buckets on the device, into 240 buckets over the requested window.**
Sending every nth row would have been less code, but a restart lives in a single row and
sampling would lose it; bucketing reads every row and carries the restart count through.
It also reads rows *outside* the window, because otherwise a restart at the window edge
is invisible. A bucket that saw no heartbeat is sent as a bare `0`, and that is the
downtime trace.

**`/api/events` is built in one String rather than streamed.** Streaming would hold the
storage mutex across the network write, and `history::add_tap()` on the other core writes
through that same mutex: a maintainer opening the log would make the user's next tap wait
on the download. 200 events is about 20 kB of heap for a moment, which this board has.

**What goes in the log**: boot with `esp_reset_reason()`, the rollback-cancelled line
that is the only record an update stuck, Wi-Fi transitions (edges, never polls), NTP
landing, every weather fetch and its error text, pain taps, page opens as the nearest
thing this device has to a login, wrong passwords, and OTA attempts and results. Wrong
passwords are rate-limited to one line a minute and are only logged when credentials
were actually sent -- a browser's first unauthenticated 401 is how it learns to ask, not
an event.

The page's JavaScript could not be executed here (no Node, see `CLAUDE.md`), so
`firmware/test/web/check_page.py` was added: unique ids, every `$('#x')` resolving, nav
tabs matching sections, bracket balance in the script, and every `/api` and `/export`
path the page uses being routed in `web.cpp`. It is a weaker check than running the page
and is not a substitute for the user looking at it.

Closes `OPEN.md` Q-012 and Q-013.

## D-017 The log and health views are admin-only; "power state" means up or down (2026-12-06)

Three constraints from the user, settling the shape of Q-012 and Q-013.

**Admin interface only.** The user asked to confirm it and the answer is yes, by audit
rather than by assumption: every route in `web.cpp` calls `auth()` -- the page itself,
every `/api/*` endpoint, both `/api/settings` methods, all three `/export/*.csv` through
`stream_file()`, and `/update` through its own `upload_authed` check. The single exception
is `/favicon.ico`, which is a static icon carrying no data. The new views sit on the same
footing. **Nothing goes on the glass**: the device keeps one screen with no menus, which
is the user's first-priority usability requirement.

Noted rather than fixed: Basic auth over plain HTTP sends the password as reversible
base64, which is the already-accepted design since maintenance is reached over the VPN.
The log concentrates diagnostics -- auth failures, SSIDs -- behind that same password. The
other direction counts too: recording failed logins is how anyone would notice probing.

**"Power state over time" is not power consumption.** The user's clarification: "It is: Is
this booted, yes or no?" So it is an up/down trace, which is exactly measurable and needs
no hardware -- a voltage graph would have needed a divider, which is what D-016 just
removed.

Implemented as a **heartbeat row every few minutes**. The device can only write while it
is running, so a present row means up and a gap means down, and the first row after a gap
with its `esp_reset_reason()` says how it came back. This also separates *booted but
offline* (heartbeat yes, Wi-Fi no) from *not booted* (no heartbeat), which is the
distinction that matters when the maintainer is not in the house.

**The unit is in production.** Stated in the same message. Every change from here reaches
it by OTA, proven working in `audit/2026-12-06-ota-1.4.1.md`. Rollback covers an image
that fails to boot, not one that boots and misbehaves, and asset changes are worse still
because they need the card rewritten in a case that was designed never to be opened again.
That raises the bar on anything touching `firmware/assets`.

## D-016 No BME280; KBJC METAR is the local pressure source (2026-12-06)

The user's call, on hardware grounds: the CrowPanel's I2C header "lacks full I2C support"
(no CSB/SDO pins, which is why the README tells you to strap them -- see D-012 era notes),
and even with that solved "the cable connects physically in the worst place possible
aesthetically for the project/case". Fixing both is more work than it is worth. Stated as
likely permanent but possibly reversed later.

**The BME280 code stays in the tree.** The user made removal conditional on saving flash
and it does not: `sensor.cpp` is **2,349 bytes** of text+rodata in a 1,966,080 byte slot,
0.12 %. Against that, removal touches 13 files, turns "reversed later" into a rewrite, and
buys nothing -- the path already self-disables, because `sensor::begin()` probes 0x76/0x77,
finds nothing and no-ops, which is how the unit has run since first boot.

**KBJC takes the slot the sensor was going to fill.** Rocky Mountain Metropolitan is about
2 miles from the house. `history.cpp` already has `local_at()` for logged samples,
`api_at()` for Open-Meteo hourly and `api_offset()` to join them on a 48-hour median
without a step; hourly METAR readings go into `add_sensor_reading()` where the sensor's
would have, and Open-Meteo keeps backfilling the 5-day graph until local history
accumulates. Keeping the abstraction is what makes this nearly free.

Chosen on 60 days of measurement, against the user's own criterion of consistency over
accuracy -- the full numbers are in `OPEN.md` Q-010. The short version: real barometers
hold their offset to 0.1-0.2 hPa overnight, and on 3-hour change KBJC-class sources sit at
residual sd 0.37-0.42 where Open-Meteo sits at 1.03 and misses `classify()`'s 0.7 hPa
"falling" threshold on **44 % of intervals**. Source type beats proximity: a real
barometer 22 miles out beat the model at the doorstep two to one.

What is given up against a wired BME280, and why it is close to the "99 % fidelity" the
user asked for: hourly cadence instead of per-minute, 0.34 hPa altimeter quantisation
instead of ~0.01, and no pressure logging during an internet outage. The pain analysis
samples at 30 minutes with a +/-12 h regression bandwidth, so hourly is ample; the losses
are sub-hourly perturbations and offline continuity.

The Weather Underground stations that started this are rejected: consistency is the one
property their dashboards cannot show, since they give a single instant and offset
stability needs weeks, which needs an API key.

**Case consequence, and it is time-sensitive.** D-004 grew the ballast well 33 mm to the
left for a vented sensor bay and cut five 3 x 8 mm vents through the back of the base.
None of it is needed. The body has not been reprinted yet (D-005), so dropping the bay
reclaims the ballast volume, deletes the vents and simplifies the part before any filament
is spent. `OPEN.md` Q-004 closes on this decision. Not yet done -- raised as Q-014.

## D-015 Every firmware change increments the version (2026-12-06)

The user's rule, stated as a constraint: "Always increment version #. Even if it is a
sub.sub.sub.sub version."

So `FW_VERSION` is bumped whenever the firmware changes, and **no two images that leave
this machine ever carry the same number** -- whether flashed over USB, handed over as a
file, or pushed by OTA. A fourth component is explicitly allowed for a trivial build.
`FW_BUILD` is bumped with it.

The prompt was my own mistake: 1.4.0 was built and handed over twice the same day with
different contents, sha256 `43b3299...` then `678fc13...`, because I treated the version
as a release marker rather than a build identity. With the version printed on the update
card (D-014) but repeated across two images, the page said "1.4.0" either way and could
not answer "is this the build I already uploaded?" -- which is the one question D-014
existed to answer.

Bumped to **1.4.1** on recording this, because 1.4.0 had already shipped twice; the image
the user is about to upload is a third distinct one and had to be distinguishable from
both. The rule is written into `CLAUDE.md` under "Versioning" and into the comment above
`FW_VERSION` in `platformio.ini`, where it will be seen by whoever edits the line.

## D-014 The update page states what is running, and uptime reads in real units (2026-12-06)

Both from the user, while setting up the first OTA test: the firmware update page should
show the running version *and* build date "to make it easier to know if it needs a
firmware or not", and the Overview should show uptime.

**The update card now leads with "Running now: 1.4.0, built 2026-12-06."** The Overview's
Firmware row carries the same pair. Without it the only way to know whether an upload was
needed -- or whether one had worked -- was to compare screenshots of the station.

**The build date is `FW_BUILD` in `platformio.ini`, bumped with `FW_VERSION`.** Three
other sources were tried and rejected, and the first one is a trap worth knowing:

| source | why not |
|---|---|
| `esp_app_get_description()` | On Arduino-ESP32 the descriptor is stamped by Espressif's prebuilt core libraries. Parsing `firmware.bin` shows `arduino-lib-builder`, `Sep 16 2026` -- it would have displayed a confident lie. |
| `__DATE__ " " __TIME__` | An incremental build need not recompile the file holding it, so the stamp can be older than the image. |
| `$UNIX_TIME` in a build flag | Works, but changes every second, so every build becomes a full rebuild (45 s against 11 s). |

So it is a release date, declared, not a build timestamp -- which is the right
granularity for "do I need to update?" anyway. The cost is that it must be bumped by
hand; the comment in `platformio.ini` sits on the line above `FW_VERSION` to make the
pairing hard to miss.

**Uptime was already on the Overview** -- as `Math.round(uptime_s/3600)+' h'`, so a
station that had just restarted read "0 h", which is exactly when a maintainer is
looking at it after an update. It now reads seconds under a minute, minutes under 90,
then "3 d 4 h".

**`FW_VERSION` went 1.3.0 to 1.4.0** for this OTA test: the device was running 1.3.0 and
so was the new build, so the test would have had no pass signal beyond the screen looking
different.

Verified without a browser, because Playwright needs Node and Node is not installed here
(gotcha recorded): the built binary contains the literal `,"build":"2026-12-06"`, the mock
server serves the real `web_page.h` and reports the new field, and nine assertions on the
served markup check that both elements exist once, are assigned from `s.firmware` and
`s.build`, that `dur()` is defined before its first use, and that the Data tab refreshes
the status. The page's own JavaScript was not executed.

Fixed on the way: `mock_server.py` read the favicon from `src/icons/favicon.h`, which
`tools/gen_favicon.py` has never written -- it writes `src/favicon.h`. The harness had
been broken since the favicon was added.

## D-013 The forecast cards carry a barometric outlook (2026-12-06)

The user asked for a barometric forecast in the forecast row, keeping three days and all
the existing data: "wondering if we can shrink/re-arrange and make it fit in the same
area while still being readable".

**The data was already on the wire.** The Open-Meteo request asks for
`hourly=pressure_msl` with `forecast_days=5` because the history graph is drawn from it
when no BME280 is fitted, so five days of *future* hourly pressure were already being
downloaded, parsed and then ignored past "now". `history::api_at()` interpolates any
timestamp. The only change needed was to stop `snapshot()` dropping it unread: the
snapshot now carries `fc_pressure_inhg[3]` and `fc_trend[3]`. No new request, no new
asset, no extra bytes over the air.

Each card shows the day's local-noon sea-level pressure with a tendency arrow. **The
arrow comes from the same `classify()` the live readout uses**, fed the day's net change
divided by 8 -- which puts it in hPa per 3 h, the units those thresholds are written in.
So "falling" means one thing across the whole product rather than needing a second set of
numbers. The arrow artwork (`ic_arrow_up/down/right`, 22 px) was already on the card.

**Paying for the fifth line.** The pane had 21 px of slack and the line costs 23. The
clock and the feels-like/wind text now share one row under the date, instead of a row
each: both are secondary, and merging them freed 32 px. "Feels like" shortened to
"Feels" so the pair fits beside the clock (349 px of 382). Net result is *more* breathing
room than before -- 29 px of slack against 21.

**Three card overflows fixed on the way**, all found by measuring rather than by eye,
and all made worse by the narrower pane of D-011:

| element | was | now |
|---|---|---|
| day name | "Wednesday" 123 px, over by 4 | abbreviated to "Wed", 47 px (the user's choice) |
| high/low | "105 / -25" 132 px, over by 13 | separator " / " to " ", 114 px |
| condition word | "Freezing drizzle" 132 px, over by 13 | `atk_r19` to `atk_r16`, 112 px |

The high/low keeps `atk_b27` and `atk_r27`: the slash was costing 18 px to say what the
bold-on-muted contrast already says. Four `static_assert`s now pin the card budget, for
the same reason D-012 added them to the pane.

**Verified in a host render at the worst case**, which the mock now produces for the
forecast too (105 against -25): weather-pane ink spans exactly x 16..397 and y 11..471,
the content box; all five rows of all three cards sit inside their 119 px boxes, the
widest being the high/low at 114; dividers unmoved at 414-415 and 703-704. Flash 86.9 %,
up about 3 KB.

## D-012 The weather pane is one column per line, and the graphs have vertical scales (2026-12-05)

Two requests, one layout. The user wanted the day and date bigger, and said the gap
between the current conditions and the forecast could pay for it; separately, "the
graphs need scales along the vertical axis".

**The header.** The date now has the pane's full width on its own line at `atk_b27`
(341 px of the 382 available), with the time smaller beneath it in `atk_r22`. It could
not simply grow in place: date and time side by side were already 373 px at `atk_b22`,
which is why the user was looking at a small date in the first place. The 10 s
maintenance hold moved to the two-line block and still works.

**The current conditions.** This is the Q-008 fix and it went further than the chosen
option. The row is now `[icon 104, with today's high and low stacked under it]` and
`[the temperature at 131 px]`, with the condition and the feels-like line full width
below. Nothing else fits beside that temperature: "105" plus the degree sign is 268 px
at the old -3 letter spacing, so the icon alone leaves 10 px over. Letter spacing went
to -6 (259 px) and the pane's side padding from 25 to 16, which gives the row 377 px of
382 and five to spare. The high and low ride in the empty space under the icon, which
the big numerals' line height was leaving unused, so they cost no height at all.

A `static_assert` now holds each of those three widths, because the whole pane width is
derived from `history::SERIES_POINTS` (D-011) and the next change to the window would
otherwise break the row silently again.

**The vertical scales.** Printed *inside* the plots' left edges as floating children, so
they cost the layout no width. That is not an aesthetic choice: a 36 px axis gutter would
drop the plot from 242 px to about 206 for 241 samples, which trips `lv_chart`'s crowded
mode and loses both the line and the pain gradient (D-009, D-011). Two numbers per graph
and no more -- at 83-94 px tall, a middle tick would sit exactly where the trace lives.
The pressure pair follows the auto-range and is re-lettered on every refresh; the pain
pair is "5" and "1", placed once. Each number is centred on its level and then clamped
inside the plot, which is what keeps the lower one off the axis bar.

**Verified in a host render by measuring pixels**, at the worst case rather than a mild
one: weather-pane ink spans exactly x 16..397, the content box, with nothing past it;
the dividers are still at 414-415 and 703-704; the scale labels read 30.09 and 29.81,
36 px wide against 37 computed from the TTF, clear of the 2 px axis bar; the pain line
still carries 143 distinct colours.

**Cost:** the pane is full. Top and bottom padding is down to 8 px and the gaps between
blocks are a few pixels rather than eighteen, which is what the user asked for, but
there is no room left for another line of text in the weather pane.

## D-011 The history graphs show 5 days at one pixel per sample (2026-12-05)

Up from 3 days, at the user's request: pressure systems move on a 2-5 day cycle, so three
days often showed less than one full swing, and correlating pain with a pressure change
needs the whole swing in view. 7 days was offered and declined -- it would have cost the
weather pane 150 px (32%).

The user asked for one pixel per 30-minute sample, so the layout is now derived from the
sample count rather than the reverse. `history::HISTORY_DAYS = 5` gives
`SERIES_POINTS = 241`, and `ui_main.cpp` computes `CHART_W = SERIES_POINTS + 1 + 2 *
CHART_PAD = 254` from it, then the history pane (287), then the weather pane as whatever
is left (414). A `static_assert` holds the crowded-mode invariant.

The `+ 1` matters: `lv_chart` sets `crowded_mode = point_cnt >= w`, with `>=` not `>`, and
that branch draws vertical bars rather than a line *and* never sends the draw event the
pain gradient needs (D-009). Exact 1:1 would have landed on the wrong side of it, so the
plot is one column wider than the sample count.

Verified in a host render: 1.004 px per sample, dividers exactly at x 414-415 and 703-704,
panes summing to 800, day gridlines every 48.4 px, and the pain line still a gradient
(61 distinct hues, up from 36 with more segments to colour). `past_days` in the
Open-Meteo request is derived from the same constant, because with no BME280 the pressure
graph is drawn from the API's hourly values.

**Cost, unresolved:** the narrower weather pane makes the current-conditions row overflow.
See `OPEN.md` Q-008 -- and note that long condition strings never fitted at the old width
either.

## D-010 The boot wordmark is artwork, not a text label (2026-12-05)

The boot screen drew "OLD MAN WEATHER" with `assets::atk_b50`, which is the pressure
readout's font and is subset to digits -- 25 codepoints, no uppercase. On hardware every
letter was a missing-glyph box.

Chosen fix: render the wordmark as an image (`tools/gen_wordmark.py` ->
`ic_wordmark_612.img`, 612x56, 68,560 bytes) at the same 50 px and 9 px tracking the
label asked for, light on the bar's own colour so no alpha channel is needed. The
alternative was widening `atk_b50` to A-Z, which would add 26 glyphs of a 50 px face to
the card to draw one fixed string once per boot, and would leave a logo dependent on the
glyph coverage of a numeric font. It was also not available: `lv_font_conv` needs Node,
which is not installed on this machine.

The Atkinson Hyperlegible TTFs stay out of the repo (`tools/fonts/` is gitignored);
only the rendered image is committed, which is what the OFL contemplates.

Verified pixel by pixel against a host render rather than by eye: all 34,272 RGB565
values identical at (94,400).

Consequence recorded as a gotcha: no check had ever drawn the boot screen, because
`test/host/build.sh` did not compile `ui_boot.cpp`. It does now.

## D-009 Pain ramp: blue, purple, yellow, orange, red, with per-button text (2026-12-05)

The previous ramp "really just shows as blue and 3 purples, and red" on the real glass.
The user chose blue / purple / yellow / orange / red:

| | colour | L* | numeral | contrast |
|---|---|---|---|---|
| 1 Least | `#1F6FC0` blue | 46.3 | white | 5.1:1 |
| 2 | `#BA15AA` purple | 44.0 | white | 5.6:1 |
| 3 | `#F2C200` yellow | 80.4 | **dark** | 10.2:1 |
| 4 | `#E8730C` orange | 61.2 | **dark** | 5.7:1 |
| 5 Worst | `#C0211C` red | 41.8 | white | 6.0:1 |

**The all-white-text rule was the real constraint, not the hue choice.** White text needs
L* below 49, and inside that dark band the only available "yellow" is a muddy olive-gold
-- so the old ramp had to detour through purple to travel from blue to red. White on a
true yellow is about 1.5:1, unreadable. So the numeral's colour is now per button. Yellow
ends up the most legible button on the strip at 10.2:1 rather than the least.

The ramp no longer falls steadily in lightness, which the previous one did deliberately.
That cue is not load-bearing here, because the severity is printed on the button as a
numeral, so colour was never the only carrier. Red/green is still avoided -- there is no
green -- which keeps the user's 2026-11-07 call. A teal-for-purple variant was offered
and declined for that reason.

Revised the same day: the first purple, `#7B4FB0`, sat only dE 32.6 from the blue and
the user asked for more separation. `#BA15AA` is dE **67.4** from the blue, still dE 84
from the red, and keeps white text at 5.6:1. It was chosen by maximising the minimum
pairwise dE across all five buttons; that minimum turns out to be capped at 35.6 by the
orange/red pair, so the purple was free to move. Before the change the tightest pair in
the strip was blue/purple, which is exactly what the user was seeing.

**The pain trend line is coloured by its own value** from the same five anchors, so the
line and the buttons agree. The pressure line stays one flat blue. Verified in a host
render, by counting pixels rather than by eye: 88 distinct colours across 36 hues on the
pain line, one on the pressure line.

Implementation note that constrains other work: LVGL 8 has no gradient-by-value for a
chart series. It works by hooking `LV_EVENT_DRAW_PART_BEGIN`, which `lv_chart` sends per
segment before drawing, carrying that segment's starting value and a mutable line
descriptor. But `lv_chart.c` sets `crowded_mode = point_cnt >= w` -- note `>=` -- and
that branch draws vertical lines itself without sending the event. **`SERIES_POINTS` must
stay strictly below the chart's content width** or the line silently reverts to one flat
colour and becomes bars.

## D-008 Touch is accepted as working; the intermittent is not chased (2026-12-05)

The user completed the whole first-time wizard on the device by touch -- Wi-Fi, location
and the rest -- and chose to call touch fine rather than investigate further.

Recorded because the concern was raised and overruled, not because it was disproved.
Earlier the same day the GT911 was absent from the I2C bus across three boots of this
same firmware, against five different reset sequences. Nothing in the firmware changed
between then and now; the board was handled repeatedly to get the SD card in and out.
The boot scan now reads `i2c: 2 device(s) answered: 0x18 0x5D` on every boot.

If touch ever fails again, the firmware says so plainly in the log --
`gt911: no answer at 0x5D -- touch is dead; check the flex cable`, once, with the poll
backed off to 1 Hz -- and the first thing to check is the flex cable and its connector,
including whether the printed case bears on either. `OPEN.md` Q-005 is closed on this
decision; the history is in `CLAUDE.md` under the first-flash notes.

## D-007 The 14.8 GB Raspberry Pi card is the station's card (2026-12-05)

The card handed over for the station held a bootable Raspberry Pi OS install from
2018-06-27 (a 43 MB vfat `boot` partition and a 14.8 GB ext4 `rootfs`), not a blank
card. Shown what was on it and offered the choice of stopping or imaging it first, the
user chose to wipe it: it is a spare. No backup was taken.

The partition table and both partitions were destroyed; the Pi install is
unrecoverable. The card is to be reformatted as a single FAT32 partition and written
with `tools/sdcard.sh`. Full record in `audit/2026-12-05-sdcard-wipe.md`, remaining work
in `OPEN.md` Q-006.

## D-006 No DHT11/DHT22, BME280 only (2026-12-05)

The user turned up a DHT (blue body, so a DHT11) and asked whether adding it was worth
anything. It is not, and they agreed: "Nope. Not going to use it."

It measures a strict subset of the BME280 -- temperature and humidity, both worse, the
DHT11 at 1 degree and 1 %RH resolution -- and **no pressure**, which is the one
measurement this project exists to make. The BME280 already logs temperature and
humidity to `/pressure.csv`; neither reaches the screen and the pain analysis uses
neither, so a second source of them adds nothing at all.

The one non-redundant use would have been a second temperature probe elsewhere in the
case, to measure how much the electronics warm the sensor bay (Q-004). Rejected: it
needs a bit-banged 1-wire driver with microsecond timing on a chip already running LVGL
on one core and the net task on the other, where an interrupt landing mid-read gives
garbage rather than an error -- and a thermometer laid in the bay for an hour answers
the same question once.

## D-005 Reprint the body rather than cut the printed one (2026-12-05)

The first body can be rescued -- the USB-C window is through a 5 mm wall and a rotary
tool would do it -- but the user chose to reprint. About 5 h for the body alone; the
retainer is unchanged and the printed one is reused. That is also why D-004 was worth
doing properly rather than working around the part in hand.

## D-004 The sensor lives in the ballast well (2026-12-05)

The user's instruction after D-003 deleted the pocket: "Adapt the other square in the
bottom of the box to fit it." That square is the ballast well, which they had not
identified -- it takes 150-250 g of weights so the case does not tip or slide when the
screen is tapped.

So the well now has two compartments behind one 4 mm divider: ballast on the right,
sensor bay on the left, vented out through the back of the base with five 3 x 8 mm
slots.

**The ballast compartment is exactly the well that was there before.** The bay is new
territory -- the well grew 33 mm to the left into base that was solid -- rather than a
slice off the ballast, which would have cost about a quarter of the weight the stability
requirement depends on. Both compartments are open-topped boxes growing off the bed and
the vents are slots through vertical walls, so nothing here bridges anything: that is
the fault in D-003 not being repeated.

Closes `OPEN.md` Q-001.

## D-003 No sensor pocket on the case (2026-12-05)

The vented BME280 pocket at the rear-left of the base is **deleted**. The user's call
after handling the first print: "The box is not needed."

Why: its hollow interior cut straight through the left cheek -- the buttress that
carries the screen's lean -- which left the top of that cheek bridging over the void.
That was the overhang visible on the printed part. With the pocket gone the cheek is
solid from the plate down to the base.

This overrides the original case requirement "the BME280 away from the electronics'
heat" (still listed in CLAUDE.md as something the user asked for). The sensor now has
no mount at all: see Q-001.

## D-002 The USB-C aperture is sized for a plug, not the socket (2026-12-05)

The left-edge window is 9.3 x 18 mm and `--check` pushes a 7.5 x 13 mm envelope through
it, standing for the overmoulded body of a right-angle plug. The receptacle itself is
only 8.94 x 3.2, and sizing the hole to that would have been a second way to get this
opening wrong.

The window stops at `x = -CAV_X` so the front datum rib is untouched, and 0.2 mm above
the retainer's groove so the retainer still has an unbroken channel to run in.

## D-001 One body, one retainer, no fasteners (2026-12-04)

Recorded in full in `CLAUDE.md`, "The case: no fasteners". Kept here as a pointer
because later decisions lean on it.
