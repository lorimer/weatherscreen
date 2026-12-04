#!/usr/bin/env bash
# Regenerates everything that lives on the microSD card, then the manifest the firmware
# checks it against. Run this, not the individual generators -- the manifest must be
# written last or the firmware will reject the card.
#
#   ./gen_assets.sh            fonts + icons + logo + manifest
#
# Needs node (for lv_font_conv), Pillow, and the Atkinson TTFs in tools/fonts -- see
# gen_fonts.sh. Afterwards, copy the result onto the card with tools/sdcard.sh.
set -euo pipefail
cd "$(dirname "$0")"

./gen_fonts.sh
python3 gen_icons.py
python3 gen_logo.py
python3 gen_favicon.py     # stays in flash: the web UI has to work without a card
python3 gen_manifest.py

echo
echo "Card contents now in firmware/assets. Next:"
echo "  tools/sdcard.sh /path/to/card      copy them onto the card"
echo "  cd firmware && pio run             rebuild against the new manifest"
