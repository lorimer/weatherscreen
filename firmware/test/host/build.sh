#!/usr/bin/env bash
# Builds the host renderer (needs `pio run` once so LVGL is downloaded) and writes PNGs to out/.
#
# The fonts and artwork are read from firmware/assets at run time, exactly as the
# station reads them off the card -- see lv_fs_host.cpp. Run tools/gen_assets.sh first
# if they are missing or stale, or ./render exits saying which file is wrong.
set -euo pipefail
cd "$(dirname "$0")"
LV=../../.pio/libdeps/station/lvgl
mkdir -p obj out
CF="-O1 -w -I. -I$LV -I../../src -DOMW_HOST -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE"
objs=()
for c in $(find $LV/src -name '*.c'); do
  o=obj/$(echo "$c" | tr '/.' '__').o; objs+=("$o")
  [ -f "$o" ] || gcc $CF -c "$c" -o "$o" &
done
wait
g++ -std=c++17 $CF -include Arduino.h render.cpp stubs.cpp lv_fs_host.cpp \
    ../../src/assets.cpp ../../src/ui_main.cpp ../../src/ui_setup.cpp \
    ../../src/ui_boot.cpp "${objs[@]}" -o render
./render
python3 -c "
from PIL import Image; import glob
for p in sorted(glob.glob('out/*.ppm')):
    Image.open(p).save(p[:-4]+'.png')
"
rm -f out/*.ppm
