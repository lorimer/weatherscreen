# Open

Questions, unresolved items and stretch goals for the weatherscreen topic. Settled
things move to `docs/decisions.md`; the longer "ideas not done" list lives in
`CLAUDE.md`.

## Q-001 Where does the BME280 go? -- CLOSED 2026-12-05

Settled by `docs/decisions.md` D-004: a vented bay in the left-hand end of the ballast
well. Kept here only as a pointer; delete on the next pass.

## Q-008 The current-conditions row overflows its pane -- CLOSED 2026-12-05

Closed by `docs/decisions.md` D-012, which took option 1 (the condition on its own
line) and had to move the high and low out of that row as well: with the big
temperature at 268 px worst case, nothing else fitted beside it and the icon.

The test gap is closed too. The host renderer's mock now reports the worst case -- 105
degrees, "Freezing drizzle", 25 mph, and a clock offset onto Wednesday, September 30 at
12:45 PM for the longest date and time strings -- instead of 72 degrees and "Sunny".

## Q-009 The station never says what its address is -- CLOSED 2026-12-07

The user could not find the station on the network and there is no way to answer that
question except the device itself. `net::ip()` exists but is only read by the maintenance
screen (`ui_setup.cpp`, the "IP address" line) and `/api/status`, which you need the
address to reach. The build logs at `CORE_DEBUG_LEVEL=2`, so nothing prints on connect.

The mDNS name is at least derivable without the device: `settings.cpp` builds it as
`oldmanweather-<mac[4]><mac[5]>` in hex unless a device name was set in the wizard. The
MAC is readable over USB with esptool without flashing. The actual IP is not recorded
anywhere, by design -- it is a DHCP lease and belongs to the network topic.

Fixed in v1.5.0 and confirmed on hardware in 1.6.0 (Q-016). `net.cpp` logs
`Wi-Fi up: 192.168.x.x as oldmanweather-xxxx / oldmanweather-xxxx.local` at **warn**
level, which is the shipped `CORE_DEBUG_LEVEL=2`, on the transition to connected -- so
`pio device monitor` answers the question from a boot. The same line is in the new event
log, but reading that needs the address it contains, so the serial line is the one that
closes this. The `wifi` event line carrying the address was confirmed on the device; the
serial half was in the same checklist bullet and was answered with it rather than quoted
back separately.

## Q-010 Weather Underground stations as a local source (raised 2026-12-06)

The user wants temperature and barometric pressure from four PWS within half a mile
instead of Open-Meteo's grid cell, averaging whichever are online. Under discussion, not
settled -- the user asked to talk it through before any code. The measurements below are
perishable, so they are recorded here rather than re-fetched later.

All four were online at 22:10 MST on 2026-12-06. References taken the same minute, both
key-free: Open-Meteo `pressure_msl` for 39.920/-105.077 was 1024.8 hPa (30.26 inHg) with
temperature 25.5 F; KDEN METAR read `A3024` (30.24 inHg), `SLP277` (1027.7 hPa,
30.35 inHg) and -6 C (21.2 F). So the reference bracket is 30.24-30.35 inHg.

| station | hardware | temp F | inHg | error vs reference |
|---|---|---|---|---|
| KCOBROOM411 Beryl Way | WeatherFlow Tempest | 19.8 | 30.23 | **-0.03 (-1 hPa)** |
| KCOBROOM395 Genie's Junction | "other" | 20.4 | 30.09 | -0.17 (-6 hPa) |
| KCOBROOM497 Haifbor572 | Vevor 7-in-1 | 19.4 | 29.95 | -0.31 (-10 hPa) |
| KCOBROOM31 Broomfield Heights | Davis Vantage Pro2 | 21.8 | 30.92 | **+0.66 (+22 hPa)** |

**Temperature: the user is right, and by a wide margin.** Open-Meteo read 25.5 F while
four independent local stations read 19.4-21.8 and KDEN read 21.2. The model was about
5 F too warm -- cold-air pooling under a clear, calm, 90 % humidity inversion, which is
exactly what a grid cell smooths away. Station mean 20.4 F, spread 2.4, sigma 0.9.

**Pressure: averaging is the wrong move, and the reason is subtle.** The four-way mean is
30.30, only +0.04 from the reference, because the Davis station's +22 hPa error nearly
cancels the other three's negatives. It looks excellent and is held together by luck.
Drop the Davis and the mean becomes 30.09 -- a **0.21 inHg (7 hPa) step**, which
`classify()` reports as "falling fast". Station availability would write fake fronts into
the pain correlation, which is the one measurement this project exists to make.

KCOBROOM411 alone is within 1 hPa of two independent references. Note also that absolute
accuracy barely matters here: pain tracks pressure *change*, so a constant offset is
harmless. **Continuity is what matters, and averaging a varying set of sources is
precisely what destroys it.**

### A week against the KBJC ASOS changes the answer (2026-12-06)

154 hourly pairs, Nov 30 to Dec 7, Open-Meteo at KBJC's coordinates against 284 KBJC
METARs. Both sources key-free. This tests the real question -- is the *current* source
good enough -- without any PWS or API key.

**Pressure: it is, and the PWS cannot improve on it.** Over 134 three-hour intervals the
model's pressure *change* tracked the airport barometer at **r = 0.836**, mean error
+0.1 hPa, sd 0.9. Of the 27 real swings of 2 hPa or more -- `classify()`'s "fast"
threshold -- the model got the **sign right on 27 of 27**, mean magnitude 2.61 against a
real 2.40. Deltas were compared on purpose: it cancels the altimeter-vs-MSL offset, so
part of that 0.9 hPa sd is the method rather than the model, which is therefore at least
this good. For pain correlation that is the entire job, and the BME280 beats it outright
at one-minute resolution with no dropouts.

**Temperature: scatter, not bias, and my first reading overstated it.** Open-Meteo's error
against the ASOS is mean **-1.4 F** -- the opposite direction from the single instant
measured above -- with sd 2.3 F and a worst case of 9.1 F. So there is no systematic warm
bias to correct; there is real noise, and a good local instrument would help.

**And the local instrument should not be these four.** The BME280 cannot do outdoor
temperature at all -- the case sits indoors, so outdoor temperature is necessarily remote.
But KBJC is key-free: a calibrated, aspirated, sited and maintained ASOS two miles away,
one HTTPS request returning about 100 bytes of text (`M03/M07 A3026`) that an ESP32 parses
with a string scan rather than a JSON document. One dependency instead of four, no API
key, no terms question, and no dropout-averaging problem. It sits about 290 ft above the
house, worth roughly 1 F -- a constant, and `api_offset()` already handles constants.

Two reasons to prefer it over the PWS cluster: four stations spanning 33 hPa on pressure
shows how carefully they are configured in general; and the 2.4 F temperature agreement
was measured at night, the most flattering possible moment. Unshielded PWS thermometers
run +2 to +5 F in daytime sun and all four would lean the same way, so agreement among
them would not expose it.

**Recommendation: drop the PWS idea.** Pressure stays as it is (Open-Meteo now, BME280
once wired). If outdoor temperature is worth improving, use KBJC METAR, not Weather
Underground. Awaiting the user's decision.

### Consistency, not accuracy, is the criterion -- and it settles this (2026-12-06)

The user's framing, which is sharper than what was being tested above: "I don't really
care if the number is accurate. I only care if it is consistent for the location... If it
is .5 today .1 tomorrow .6 the next day and -.3 the day after, that is useless to me."
Then proximity, subject to not being so far away that real fluctuations are missed.

Measured over **60 days, 1,440 hours**, four Front Range ASOS plus Open-Meteo at BJC's
coordinates. All key-free (Iowa State's ASOS archive, `mesonet.agron.iastate.edu`).

**Offset stability -- daily-mean bias, hPa:**

| pair | bias | day-to-day sd | typical overnight shift | worst |
|---|---|---|---|---|
| BJC-EIK (8 mi) | +1.01 | 0.46 | 0.16 | 0.83 |
| BJC-DEN (20 mi) | +0.62 | 0.22 | 0.10 | 0.54 |
| BJC-APA (22 mi) | +0.15 | 0.36 | 0.19 | 1.52 |
| model-BJC | -5.69 | **3.16** | **1.48** | **5.08** |

Real barometers hold a bias that sits still, shifting 0.1-0.2 hPa overnight -- exactly the
"consistently high" case the user says is fine. The -5.69 absolute figure is partly an
artefact of comparing model MSL against altimeter settings, which use different
reductions; the day-to-day wander is not an artefact, it is the season cooling from
October to December changing that relationship.

**3-hour change, which cancels any definitional offset -- and this is the number:**

| | r | residual sd | exceeds 0.7 hPa |
|---|---|---|---|
| BJC vs EIK, 8 mi | 0.973 | 0.37 | **2.2 %** |
| BJC vs DEN, 20 mi | 0.964 | 0.42 | 3.5 % |
| BJC vs APA, 22 mi | 0.948 | 0.49 | 6.2 % |
| **model vs BJC** | 0.875 | **1.03** | **44.3 %** |

`classify()` calls 0.7 hPa per 3 h "falling". **The model misses that threshold against a
real barometer on 44 % of intervals; two real barometers 8 miles apart on 2.2 %**, and
0.37 is the altimeter rounding floor, so they are statistically indistinguishable.

Three conclusions:

1. **Source type dominates proximity.** A real barometer 22 miles away (sd 0.49) beats a
   model at the doorstep (sd 1.03) two to one. Within ~20 miles distance barely registers.
   What is missed at *any* distance is sub-hourly local perturbation, which is a sampling
   rate limit rather than a distance one -- only the BME280 has the cadence.
2. **This is a live defect, not an improvement.** With no BME280 wired, the station's
   pressure graph and trend word come from Open-Meteo today, so the trend arrow is wrong
   more often than right at the margin. Raised as Q-011.
3. **The user's criterion is what rules out the WU stations**, and more cleanly than the
   accuracy argument. Consistency is the one property that cannot be checked on them: one
   instant per station is all the dashboards give, and offset stability needs weeks, which
   needs the API key. They would be the unmeasurable option chosen over a measured one.

**Settled enough to act on: KBJC alone is a defensible standalone pressure source, not
just a fallback.** The BME280 still wins on cadence, resolution and working offline.
Open-Meteo stays for forecast only -- METAR has none. Awaiting the user's go-ahead.

## Q-011 The shipped pressure trend comes from the 44 % source (raised 2026-12-06)

Fallout from Q-010. Until a BME280 is wired, `history::merged_at()` fills the pressure
series from Open-Meteo's hourly `pressure_msl`, which over 60 days disagreed with a real
barometer 2 miles away by more than `classify()`'s 0.7 hPa "falling" threshold on 44.3 %
of 3-hour intervals. So the pressure trend word and arrow on the screen, and the pressure
half of the pain correlation this project exists to compute, are currently built on a
source that is wrong at the margin more often than right.

Not a regression -- it has been true since the API became the no-sensor fallback -- but it
was never quantified before. Fixed by either wiring the BME280 or adding KBJC as the
no-sensor source in place of Open-Meteo. Verify: re-run the 3-hour residual comparison
against KBJC with the new source and expect sd near 0.4 rather than 1.0.

Open questions for the user:
- Is a WU API key available? `api.weather.com`'s PWS endpoint needs one (free to PWS
  owners). The dashboard pages cannot be read on-device -- megabytes of JS app shell.
- Worth comparing: Synoptic Data's API carries CWOP/MADIS stations *with QC flags* and
  answers a radius query in one request, which would solve the calibration problem
  properly rather than hoping errors cancel. Also needs a free token.
- Should pressure simply come from the BME280 once it is wired? Zero miles, one
  instrument, no dropouts, and it is the sensor this project was designed around. That
  would leave the stations doing what they are demonstrably good at: temperature, which
  the BME280 cannot measure because it sits in the case (Q-004).

## Q-012 Admin interface: an event log view -- CLOSED 2026-12-06

Built in v1.5.0; the shape is recorded in `docs/decisions.md` D-018. The open decisions
listed here were settled by making them: a 120-slot ring (9 kB, enough to outlive the
milliseconds between logging and the next flush, not enough to matter as storage), a
256 kB cap on `events.csv` rolling to one `.1`, and a view that is newest-first with an
"Problems only" filter and a CSV download.

Not yet seen by the user on the real unit: the firmware is built but not uploaded.

## Q-013 Admin interface: a health dashboard -- CLOSED 2026-12-06

Built in v1.5.0 (`docs/decisions.md` D-018). The one thing that could not be measured as
stated was settled by the user first: "power state" is booted or not booted, so it is the
presence of heartbeat rows, not a voltage. The Health tab draws four traces over 24 h /
2 days / a week / a month -- powered, Wi-Fi connected, signal, lowest free heap -- with
restart ticks, and tiles for the fraction of the range the unit was running and online.

Still only a proposal in the list above and **not** built: per-feed last-success age and
consecutive-failure counts. The event log answers the same question by showing every
fetch and its error, so this is a stretch goal, not a gap.

## Q-016 What to check when 1.6.0 is flashed -- CLOSED 2026-12-07, all of it passed

The user flashed 1.6.0 and reported every item on this checklist as passing:
the `boot`, `wifi` and `weather` event lines; the Status tab's 24-hour view showing the
outage where the unit was being flashed, with a restart tick at the end of it; the
Screen tab at half size and then at full size; and `/events.csv` + `/health.csv` on the
card with headers. `audit/2026-12-07-ota-1.6.0.md` records what that proves, in
particular that the `esp_task_wdt_reset()` in the row loop of `/screen.bmp` is in the
right place -- a full-size 1.1 MB image streamed without tripping the watchdog.

So the 1.5.0 and 1.6.0 web work has now run on hardware. What is still unexercised is
the caps on the two new CSVs and their single `.1` roll, which need about a month of
rows to reach 256 kB.

## Q-015 A full access log, separate from the event log (raised 2026-12-06)

Not built, and not wanted yet: "I mostly won't care." Recorded because the reasoning is
worth keeping, and because this is the thing to build if the question ever becomes "what
did someone do in here", rather than "did someone get in".

Page opens and wrong passwords stay in the event log -- they are the access record and
they are rare (`docs/decisions.md` D-019). Every *other* request is routine traffic: the
page fires a dozen API calls per visit, so logging those as events would bury the
diagnostics. If they are ever wanted they belong in their own file (`/access.csv`: time,
IP, method, path, status) with its own cap.

## Q-014 Delete the sensor bay from the case -- CLOSED 2026-12-06, too late

Raised and overtaken within the hour: the body is already printed and the apparatus is in
production. The bay stays.

It is harmless and in fact useful. Both compartments of the ballast well are open-topped
boxes either side of a 4 mm divider, so **put ballast in the sensor bay as well** and the
33 mm D-004 spent on it comes back as mass, which is what the stability requirement wanted
in the first place. The five 3 x 8 mm vents through the back of the base now vent an empty
box; they are a dust path and nothing more.

Do not reprint for this. If the body is ever reprinted for another reason, drop the bay
and the vents then.

## Q-002 The bottom-edge connector opening (raised 2026-12-05)

`EDGE_OPENINGS` still cuts the bottom wall for the connector at x 41.06..49.06, which is
another of the same blocks as the battery socket. Nothing in this build plugs into it.
Kept because it costs nothing and the first print has it. Delete it on the next change
to that wall if it is still unused.

## Q-003 Reprint or cut the printed body? -- CLOSED 2026-12-05

Settled by `docs/decisions.md` D-005: reprint the body, reuse the printed retainer.

## Q-004 The sensor bay is open at the top -- CLOSED 2026-12-06

Moot. `docs/decisions.md` D-016 abandons the BME280, so there is no sensor bay to vent
and no logged temperature to check against a thermometer. Removing the bay itself is
Q-014.

## Q-005 Touch was dead, then worked -- CLOSED 2026-12-05

Closed by `docs/decisions.md` D-008: the user completed the setup wizard by touch and
chose to accept it. The boot scan reports the GT911 at 0x5D on every boot. The cause of
the three dead boots was never established; the leading theory is a flex cable that
reseated through handling. Kept as a pointer, because if touch fails in service this is
the history.

## Q-007 Wi-Fi AUTH_EXPIRE on every boot -- CLOSED 2026-12-05

Benign. The station shows a real forecast, so it associates, reaches Open-Meteo over
HTTPS and parses the response. The `[W][STA.cpp:145] Reason: 2 - AUTH_EXPIRE` line at
about t = 3.6 s is a first-attempt failure that the retry fixes, and the build logs at
`CORE_DEBUG_LEVEL=2` so the success that follows is silent. Not worth chasing.

Nothing was wrong with mDNS either, most likely: `oldmanweather-5730.local` was a guess
at the hostname and this laptop is not necessarily on the same VLAN as the station.

## Q-006 Write the SD card -- CLOSED 2026-12-05

Done. The card is a single 14.8 GB FAT32 partition labelled `WEATHER` carrying
`/assets` (38 files, 632 KB), verified against `assets_manifest.h` on size and CRC32.
Record in `audit/2026-12-05-sdcard-wipe.md`.

The card itself was never faulty -- `udisks`'s `Block.Format` cannot wipe it in this
reader and leaves a phantom partition node behind, which looked like a card that would
not hold writes. The user reformatted it directly instead. Gotcha recorded in
`CLAUDE.md`.
