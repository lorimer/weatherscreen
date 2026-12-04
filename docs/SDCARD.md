# The microSD card

The card is **required**, not optional. Everything the screens are drawn with -- all 14
fonts and all 24 pieces of artwork -- is read off it at boot. Without it the station
boots, joins Wi-Fi, answers on the web and accepts software updates, but the screen
shows only a diagnostic saying the card is missing.

That is a deliberate trade. The CrowPanel has 4 MB of flash against the 16 MB this
project was designed around, and keeping 529 KB of generated assets out of the firmware
is what leaves room for two app slots -- which is what makes over-the-air updates with
automatic rollback possible. `FLASH_BUDGET.md` has the numbers.

## What goes on it

```
/assets/atk_b131.font  ... 14 LVGL binary fonts      143 KB
/assets/ic_rain_104.img ... 24 images, RGB565         385 KB
/pain.csv                   written by the station
/pressure.csv               written by the station
```

The firmware never writes to `/assets`, and nothing in this process touches the two log
files -- they survive rewriting the assets.

## Preparing a card

An 8-32 GB card formatted **FAT32** (or FAT16). Long filenames are fine; exFAT is not
supported.

```bash
tools/gen_assets.sh                  # regenerate everything, then the manifest
tools/sdcard.sh /media/you/OMW       # copy it onto the mounted card
tools/sdcard.sh --check /media/you/OMW
```

`gen_assets.sh` writes `firmware/assets/`, which is committed, so a card can be written
without Node, Pillow or the Atkinson TTFs -- those are only needed to change the assets
themselves.

## Why the firmware checks the card

`tools/gen_manifest.py` records the size and CRC32 of every file in
`firmware/src/assets_manifest.h`, and the loader checks both before using anything. Two
failure modes made that worth the few milliseconds it costs:

- **An update replaces the firmware but not the card.** OTA is the normal way this
  station is maintained, so a unit can easily end up running new code against an older
  build's fonts. The glyph tables have moved; the offsets are read as garbage.
- **A tired or half-written card.** Short reads and bit rot on cheap cards are ordinary.

Either one hands LVGL a corrupt font and crashes it somewhere that gives no hint of the
cause. Checked, they become one line on the screen instead.

## When the card is wrong

The station shows the diagnostic screen: the file at fault, what to do about it, and the
address that still answers. The same text appears as **Screen assets** on the web
status page, which is how to see it without being in the house.

| On screen | What happened |
|---|---|
| `no card or filesystem to read assets from` | No card, not seated, or not FAT32 |
| `atk_b27.font: not on the card` | `/assets` is missing or incomplete |
| `atk_b27.font: wrong size for this firmware` | Card written for a different build |
| `ic_rain_104.img: corrupt, or written by another build` | Card written for a different build, or failing |
| `atk_b131.font: out of PSRAM` | Should not happen; 8 MB against 385 KB of images |

The fix for the middle three is always the same: `tools/gen_assets.sh` is not needed,
just `tools/sdcard.sh` from the firmware build that is actually on the unit.

## Changing the assets

Any change to the fonts or artwork changes the manifest, which means the firmware and
the card have to move together. Regenerate, rebuild, flash, **then** rewrite the card --
or the unit will refuse the old one, which is the intended behaviour and not a fault.

The bring-up rig (`TEST_RIG.md`) has no card slot and 16 MB of flash, so it reads the
same files out of its own filesystem: `pio run -e tdisplay -t uploadfs` after copying
`firmware/assets` into `firmware/data`. The loader does not know the difference.
