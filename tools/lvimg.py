"""The .img container that the firmware's asset loader reads off the microSD card.

The artwork used to be compiled into the firmware as C arrays. On the CrowPanel's 4 MB
of flash that cost 385 KB of the image and, with the fonts, was what made a second OTA
slot impossible -- so it moved to the card instead. See docs/FLASH_BUDGET.md.

The container is deliberately our own rather than LVGL's .bin image format: the firmware
loads these whole into PSRAM and hands LVGL an ordinary lv_img_dsc_t, which keeps
zooming and the image cache working exactly as they did from flash. LVGL's own file
sources go through its line-by-line decoder, which does not support lv_img_set_zoom --
and the boot screen zooms the mark.

  offset  size  field
  0       4     magic "OMWI"
  4       2     format version
  6       2     colour format (LV_IMG_CF_TRUE_COLOR = 4)
  8       2     width in pixels
  10      2     height in pixels
  12      4     pixel data length in bytes
  16      ...   pixel data, RGB565 little-endian (LV_COLOR_16_SWAP = 0)

The 16-byte header leaves the pixel data 2-byte aligned, which RGB565 needs.
"""
import struct
from pathlib import Path

MAGIC = b"OMWI"
VERSION = 1
CF_TRUE_COLOR = 4  # LV_IMG_CF_TRUE_COLOR
HEADER = "<4sHHHHI"


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def write_img(path, img):
    """Writes a Pillow RGB image as one .img file. Returns the file size in bytes."""
    w, h = img.size
    px = bytearray()
    for r, g, b in img.getdata():
        v = rgb565(r, g, b)
        px += bytes((v & 0xFF, v >> 8))
    blob = struct.pack(HEADER, MAGIC, VERSION, CF_TRUE_COLOR, w, h, len(px)) + px
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(blob)
    return len(blob)
