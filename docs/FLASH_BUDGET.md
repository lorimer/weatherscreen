# Flash budget

The Elecrow CrowPanel carries an **ESP32-S3-WROOM-1-N4R8: 4 MB of flash**, where the
Waveshare 7B this project was designed around had 16 MB. Everything here follows from
that one number.

## Where it stands

| | bytes |
|---|---|
| App, as built (`pio run -e station`) | **1,705,666** |
| `app0` / `app1` in `partitions_4mb.csv` | 1,966,080 each |
| Headroom | 260,414 (13 %) |
| Read off the microSD card instead | 537,984 |

Two app slots, so **OTA works, with automatic rollback**. That was an explicit
requirement -- a family member maintains this remotely over the VPN, so nobody has to
visit -- and it is the reason the assets are on the card.

## How it got there

The first build for this board was 2,246,882 bytes with every font and image compiled
in. That fit a single 3 MB slot with room to spare, but a second copy of it did not fit
anywhere on a 4 MB chip: the largest two slots the layout allows were 1,900,544 bytes
each, and the app was 346,338 bytes over.

Moving the generated assets to the card took 541,216 bytes out of the image:

| | in flash, before | on the card now |
|---|---|---|
| Fonts, 14 sizes | ~298 KB | 143,376 |
| Weather icons, 104 px and 50 px sets | ~263 KB | 269,592 |
| Boot logo, 250 x 250 | ~122 KB | 125,016 |

The fonts are smaller on the card than in flash because LVGL's binary format packs the
per-glyph descriptors tighter than the structs it expands them into; the images are
slightly larger because each carries a 16-byte header.

With the assets gone, the filesystem partition could shrink too -- it was the log store
for a unit with no card, and a unit with no card now has no screen either -- which paid
for another 64 KB in each slot. The result is 1,966,080 a side.

See `SDCARD.md` for what the card holds and how the firmware checks it.

## What is still in flash, and the one lever left

LVGL's own Montserrat faces stay compiled in, because they are what the card
diagnostic screen is drawn with: it cannot depend on the assets whose absence it is
reporting.

| | bytes |
|---|---|
| `lv_font_montserrat_48` | 97,985 |
| `lv_font_montserrat_28` | 38,557 |
| `lv_font_montserrat_14` | 14,905 |
| Web page + favicon | ~35,000 |

**Montserrat 48 is 98 KB for a single glyph.** It renders `LV_SYMBOL_OK`, the check
mark that confirms a pain tap, and nothing else except the diagnostic screen's title.
Dropping it would take the app to about 1.61 MB and the headroom to 21 %. It is not
done here because the two ways to do it both cost something real:

- Draw the check mark as an image on the card. It sits on five differently coloured
  buttons, so it needs either five variants or an 8-bit alpha image -- the second means
  teaching `tools/lvimg.py` a colour format it does not have yet.
- Put a symbol font on the card. LVGL's symbols come from FontAwesome 5 Free Solid,
  which would be a new font dependency to fetch and track alongside Atkinson. This
  would also let Montserrat 28 go, since it is only there for the keyboard's symbols,
  for about 137 KB in all.

Montserrat 14 should stay whatever happens: it is `LV_FONT_DEFAULT`, and a widget
created without an explicit font falls back to it.

## Keeping an eye on it

```bash
cd firmware && pio run -e station        # prints "Flash: ... used N bytes from 1966080"
```

To see where the remaining bytes are, read them from the ELF rather than from source
file sizes -- a hex array in a `.c` file is about five times its byte count:

```bash
NM=~/.platformio/packages/toolchain-xtensa-esp32/bin/xtensa-esp32-elf-nm
$NM -S --radix=d .pio/build/station/firmware.elf | sort -k2 -n -r | head -40
```

## If a 16 MB board turns up

The Waveshare 7B still builds (`pio run -e waveshare`) and has 16 MB, two 6.25 MB slots
and the same OTA. It reads its assets off the card the same way, because having one
loading path is worth more than the flash it would save there.
