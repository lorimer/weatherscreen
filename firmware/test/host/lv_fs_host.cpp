// LVGL file-system driver 'S' for the host renderer: the other half of assets_fs.h.
//
// On the station the assets come off the microSD card; here they come out of
// firmware/assets, which is the directory that gets copied onto the card. Everything
// above the driver -- the manifest check, LVGL's font loader, the .img container -- is
// the same code in both, so this build really does exercise asset loading rather than
// standing in for it. A truncated .font file fails here first.
//
// Override the directory with OMW_ASSETS_ROOT if the renderer is run from elsewhere.
#include <lvgl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../src/assets_fs.h"

namespace assets {
namespace {

lv_fs_drv_t drv;

const char* root() {
  const char* r = getenv("OMW_ASSETS_ROOT");
  return r ? r : "../..";  // build.sh runs ./render from test/host
}

void* fs_open(lv_fs_drv_t*, const char* path, lv_fs_mode_t mode) {
  if (mode != LV_FS_MODE_RD) return nullptr;
  char full[512];
  snprintf(full, sizeof full, "%s%s", root(), path);
  return fopen(full, "rb");
}

lv_fs_res_t fs_close(lv_fs_drv_t*, void* fp) {
  fclose((FILE*)fp);
  return LV_FS_RES_OK;
}

lv_fs_res_t fs_read(lv_fs_drv_t*, void* fp, void* buf, uint32_t btr, uint32_t* br) {
  *br = (uint32_t)fread(buf, 1, btr, (FILE*)fp);
  return LV_FS_RES_OK;
}

lv_fs_res_t fs_seek(lv_fs_drv_t*, void* fp, uint32_t pos, lv_fs_whence_t whence) {
  int w = whence == LV_FS_SEEK_CUR ? SEEK_CUR : whence == LV_FS_SEEK_END ? SEEK_END : SEEK_SET;
  return fseek((FILE*)fp, (long)pos, w) == 0 ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

lv_fs_res_t fs_tell(lv_fs_drv_t*, void* fp, uint32_t* pos) {
  *pos = (uint32_t)ftell((FILE*)fp);
  return LV_FS_RES_OK;
}

}  // namespace

bool register_fs() {
  static bool done = false;
  if (done) return true;
  lv_fs_drv_init(&drv);
  drv.letter = 'S';
  drv.open_cb = fs_open;
  drv.close_cb = fs_close;
  drv.read_cb = fs_read;
  drv.seek_cb = fs_seek;
  drv.tell_cb = fs_tell;
  lv_fs_drv_register(&drv);
  done = true;
  return true;
}

}  // namespace assets
