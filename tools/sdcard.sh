#!/usr/bin/env bash
# Copies the firmware's assets onto a microSD card.
#
#   ./sdcard.sh /media/me/OMW          a mounted FAT32 card
#   ./sdcard.sh --check /media/me/OMW  verify a card without writing to it
#
# The card must be FAT32 (or FAT16). The firmware looks for /assets on it, and keeps
# its own logs -- pain.csv and pressure.csv -- at the root, which this never touches.
set -euo pipefail
cd "$(dirname "$0")"
SRC=../firmware/assets

check=0
if [ "${1:-}" = "--check" ]; then check=1; shift; fi
DEST=${1:-}
if [ -z "$DEST" ]; then
  echo "usage: $0 [--check] /path/to/mounted/card" >&2
  exit 2
fi
[ -d "$DEST" ] || { echo "$DEST is not a mounted directory" >&2; exit 2; }
[ -d "$SRC" ] || { echo "no $SRC; run ./gen_assets.sh first" >&2; exit 2; }

if [ "$check" = 1 ]; then
  fail=0
  for f in "$SRC"/*.font "$SRC"/*.img; do
    n=$(basename "$f")
    if [ ! -f "$DEST/assets/$n" ]; then
      echo "missing:  $n"; fail=1
    elif ! cmp -s "$f" "$DEST/assets/$n"; then
      echo "differs:  $n"; fail=1
    fi
  done
  for f in "$DEST"/assets/*; do
    n=$(basename "$f")
    [ -f "$SRC/$n" ] || { echo "stray:    $n"; fail=1; }
  done
  [ "$fail" = 0 ] && echo "card matches firmware/assets" || echo "card does NOT match; re-run without --check"
  exit "$fail"
fi

mkdir -p "$DEST/assets"
# Delete first: a leftover asset from an older build is a file the firmware will load
# and reject, and the message on screen is clearer if it is simply absent.
rm -f "$DEST"/assets/*.font "$DEST"/assets/*.img
cp "$SRC"/*.font "$SRC"/*.img "$DEST/assets/"
sync
n=$(ls -1 "$DEST/assets" | wc -l)
echo "copied $n files ($(du -sh "$DEST/assets" | cut -f1)) to $DEST/assets"
echo "verify with: $0 --check $DEST"
