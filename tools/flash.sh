#!/usr/bin/env bash
# Flashes the station over USB *without* destroying its settings.
#
#   ./flash.sh                 update the app only -- keeps Wi-Fi, location, password
#   ./flash.sh --factory       clean install: erases the whole chip first
#   ./flash.sh --port /dev/ttyUSB1 ...
#
# Why this script exists. The build produces .pio/build/station/firmware.factory.bin, a
# single merged image meant for factory programming, and writing it at offset 0 is the
# obvious thing to do. It is also destructive: the merged image is contiguous from 0x0 to
# about 0x1B75D0, and the nvs partition sits at 0x9000..0xE000 inside that span, filled
# with 0xFF. So flashing it wipes every stored setting and drops the station back into
# the first-time wizard. That cost the user their Wi-Fi and location setup on 2026-12-05.
#
# An ordinary update only needs the app, which lives at 0x10000 and nowhere near nvs.
# `pio run -t upload` is also safe, because it writes bootloader, partitions, boot_app0
# and the app at their separate offsets and never touches 0x9000.
#
# What each mode preserves:
#                        settings (nvs)   OTA state   logs on the card   LittleFS logs
#   (default, app only)        kept         kept           kept              kept
#   --factory                  WIPED        wiped          kept              WIPED
set -euo pipefail
cd "$(dirname "$0")"
BUILD=../firmware/.pio/build/station
PORT=/dev/ttyUSB0
BAUD=921600
MODE=app

while [ $# -gt 0 ]; do
  case "$1" in
    --factory) MODE=factory; shift ;;
    --port) PORT=$2; shift 2 ;;
    --baud) BAUD=$2; shift 2 ;;
    -h|--help) sed -n '2,8p' "$0"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

ESPTOOL=${ESPTOOL:-$HOME/.platformio/penv/bin/esptool}
[ -x "$ESPTOOL" ] || ESPTOOL=esptool
[ -c "$PORT" ] || { echo "no serial port at $PORT -- is the display plugged in?" >&2; exit 1; }

common="--port $PORT --baud $BAUD --chip esp32s3"

if [ "$MODE" = factory ]; then
  IMG=$BUILD/firmware.factory.bin
  [ -f "$IMG" ] || { echo "no $IMG -- run 'pio run -e station' first" >&2; exit 1; }
  echo "FACTORY flash: this ERASES the chip, including Wi-Fi, location and the"
  echo "maintenance password. The station will come up in the first-time wizard."
  printf 'Type ERASE to continue: '
  read -r a; [ "$a" = ERASE ] || { echo "cancelled"; exit 1; }
  $ESPTOOL $common erase_flash
  $ESPTOOL $common write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x0 "$IMG"
else
  IMG=$BUILD/firmware.bin
  [ -f "$IMG" ] || { echo "no $IMG -- run 'pio run -e station' first" >&2; exit 1; }
  echo "App update, keeping settings: writing $(stat -c%s "$IMG") bytes at 0x10000"
  $ESPTOOL $common write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x10000 "$IMG"
fi
echo
echo "done. Watch it come up with:  pio device monitor -p $PORT"
