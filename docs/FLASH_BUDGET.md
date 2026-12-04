# Flash budget, and why there is no OTA

The Elecrow CrowPanel carries an **ESP32-S3-WROOM-1-N4R8: 4 MB of flash**, where the
Waveshare 7B this project was designed around had 16 MB. Everything below follows from
that one number.

## Where it stands

| | bytes |
|---|---|
| App, as built today (`pio run -e station`) | **2,246,882** |
| `app0` in `partitions_4mb.csv` | 3,145,728 |
| Headroom | 898,846 (29 %) |

The product fits comfortably. What does **not** fit is a second copy of it.

## Why OTA is gone

OTA writes the new firmware into a second app partition and only then switches over.
That is also what makes automatic rollback possible: if the new image crashes in its
first minute, the bootloader goes back to the old one. It needs **two** app slots.

The best two-slot layout 4 MB allows:

```
0x009000  nvs        20 KB
0x00E000  otadata     8 KB
0x010000  app0     1,900,544     <- the app must fit in this
0x1E0000  app1     1,900,544
0x3B0000  littlefs   256 KB
0x3F0000  coredump    64 KB
```

The app is **346,338 bytes (338 KB) too big** for that slot.

## What 338 KB would cost

Generated assets are 717.6 KB of the image:

| | KB |
|---|---|
| Fonts, 14 sizes | 298.0 |
| Weather icons, 104 px and 50 px sets | 262.9 |
| Boot logo, 250 x 250 | 122.1 |
| Web page + favicon | 34.6 |

Three levers, roughly in order of what they cost the product:

1. **Merge near-identical font sizes** — about 80 KB. After the 800x480 rescale,
   `atk_b23`/`atk_b22` and `atk_b17`/`atk_b16` differ by one pixel. Merging each pair
   is close to invisible and would need edits at maybe a dozen call sites.
2. **Move the boot logo out of flash** — 122 KB. It would live in LittleFS and be
   loaded at boot, so a unit whose filesystem is empty gets no boot screen.
3. **Move the weather icons out of flash** — up to 263 KB, same trade.

Doing all three gets under the slot, but note what it does to the rest of the layout:
LittleFS drops from 896 KB to 256 KB *and* has to hold the assets, which leaves almost
nothing for the thing it exists for — being the log store when no SD card is fitted.
In practice a unit set up that way needs an SD card, which the README currently calls
optional.

## The decision, and who makes it

This is a trade between **"a family member can update it over the VPN"** and **"the boot
screen and the no-SD fallback keep working"**. CLAUDE.md records remote maintenance as
an explicit requirement — "Family members maintain it remotely (web UI + OTA over VPN),
so nobody has to visit" — so this is not a call to make quietly in a commit.

Until it is decided, the shipped layout is the single 3 MB slot, which is also what
Elecrow themselves ship for this board. Switching is a change to one file,
`partitions_4mb.csv`, plus the matching work above.

A fourth option worth naming: **the Waveshare 7B still builds** (`pio run -e waveshare`)
and still has 16 MB, two 6.25 MB slots and working OTA with rollback. If one turns up,
nothing here has to be given up.

## Keeping an eye on it

```bash
cd firmware && pio run -e station        # prints "Flash: ... used N bytes from 3145728"
```

The asset breakdown above comes from the ELF, not from source file sizes — a hex array
in a `.c` file is about five times its byte count:

```bash
nm -S --radix=d .pio/build/station/firmware.elf | \
  awk '$2 ~ /^[0-9]+$/ && $4 ~ /glyph_bitmap|^ic_/ {s += $2} END {printf "%.1f KB\n", s/1024}'
```
