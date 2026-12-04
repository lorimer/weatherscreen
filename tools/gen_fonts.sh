#!/usr/bin/env bash
# Regenerates the LVGL fonts in firmware/assets from Atkinson Hyperlegible.
#
# These are LVGL's binary font format, loaded off the microSD card at boot by
# src/assets.cpp -- not C arrays compiled into the firmware. 298 KB of flash is the
# difference, and on a 4 MB board that is most of what pays for the second OTA slot.
# See docs/FLASH_BUDGET.md. Run tools/gen_assets.sh afterwards to refresh the manifest.
# Needs: npm i lv_font_conv@1.5.3   (run from this tools/ folder)
# Fonts: put AtkinsonHyperlegible-Regular.ttf and -Bold.ttf in tools/fonts/ from
#   https://github.com/google/fonts/tree/main/ofl/atkinsonhyperlegible (SIL OFL 1.1)
set -euo pipefail
cd "$(dirname "$0")"
REG=${REG:-fonts/AtkinsonHyperlegible-Regular.ttf}
BOLD=${BOLD:-fonts/AtkinsonHyperlegible-Bold.ttf}
OUT=../firmware/assets
CONV=${CONV:-npx lv_font_conv}
mkdir -p "$OUT"

ASCII="0x20-0x7E"
EXTRA="0xB0,0xB7"   # degree sign, middle dot

gen() { # name file size range
  # --no-compress because LV_USE_FONT_COMPRESSED is 0 in include/lv_conf.h: the
  # firmware's font loader cannot inflate RLE glyphs.
  $CONV --no-compress --format bin --bpp 4 --size "$3" --font "$2" -r "$4" \
        -o "$OUT/$1.font"
  echo "  $1"
}

echo "Generating fonts into $OUT"
# Sizes are the original 1024x600 design scaled by 800/1024 = 0.78125, rounded. Both
# panels are 7 inch, so equal pixel fractions are equal physical sizes: this keeps the
# type exactly as large on the glass as the approved mockup had it, which is the whole
# point for an elderly reader. The names carry the pixel size, so they all changed.
gen atk_b131 "$BOLD" 131 "0x30-0x39,0x2D,0xB0"
gen atk_b50  "$BOLD" 50  "0x30-0x39,0x2D,0x2E,0x20"
gen atk_b38  "$BOLD" 38  "0x30-0x39"
gen atk_b31  "$BOLD" 31  "$ASCII,$EXTRA"
gen atk_b27  "$BOLD" 27  "$ASCII,$EXTRA"
gen atk_b23  "$BOLD" 23  "$ASCII,$EXTRA"
gen atk_b22  "$BOLD" 22  "$ASCII,$EXTRA"
gen atk_b17  "$BOLD" 17  "$ASCII,$EXTRA"
gen atk_b16  "$BOLD" 16  "$ASCII,$EXTRA"
gen atk_r27  "$REG"  27  "$ASCII,$EXTRA"
gen atk_r23  "$REG"  23  "$ASCII,$EXTRA"
gen atk_r22  "$REG"  22  "$ASCII,$EXTRA"
gen atk_r19  "$REG"  19  "$ASCII,$EXTRA"
gen atk_r16  "$REG"  16  "$ASCII,$EXTRA"
