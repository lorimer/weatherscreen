// LVGL file-system driver 'S', over whatever storage::begin() settled on -- the
// microSD card on a station, internal flash on the bring-up rig, which has no slot and
// 16 MB to spare (pio run -e tdisplay -t uploadfs).
//
// Read-only on purpose. The only thing that reads through LVGL is the asset loader,
// and the logs are written with the Arduino filesystem API directly, so there is no
// reason to expose a writable path into the card from inside the drawing library.
#include "assets_fs.h"

#include <FS.h>
#include <lvgl.h>

#include "storage.h"

namespace assets {
namespace {

lv_fs_drv_t drv;
bool registered = false;

void* fs_open(lv_fs_drv_t*, const char* path, lv_fs_mode_t mode) {
  if (mode != LV_FS_MODE_RD) return nullptr;
  File f = storage::fs().open(path, FILE_READ);
  if (!f || f.isDirectory()) return nullptr;
  return new File(f);  // File is a handle; the copy shares the open file
}

lv_fs_res_t fs_close(lv_fs_drv_t*, void* fp) {
  File* f = (File*)fp;
  f->close();
  delete f;
  return LV_FS_RES_OK;
}

lv_fs_res_t fs_read(lv_fs_drv_t*, void* fp, void* buf, uint32_t btr, uint32_t* br) {
  int n = ((File*)fp)->read((uint8_t*)buf, btr);
  if (n < 0) {
    *br = 0;
    return LV_FS_RES_UNKNOWN;
  }
  *br = (uint32_t)n;
  return LV_FS_RES_OK;
}

lv_fs_res_t fs_seek(lv_fs_drv_t*, void* fp, uint32_t pos, lv_fs_whence_t whence) {
  SeekMode m = whence == LV_FS_SEEK_CUR ? SeekCur : whence == LV_FS_SEEK_END ? SeekEnd : SeekSet;
  return ((File*)fp)->seek(pos, m) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

lv_fs_res_t fs_tell(lv_fs_drv_t*, void* fp, uint32_t* pos) {
  *pos = (uint32_t)((File*)fp)->position();
  return LV_FS_RES_OK;
}

}  // namespace

bool register_fs() {
  if (!storage::ready()) return false;  // no card and no internal filesystem
  if (registered) return true;
  lv_fs_drv_init(&drv);
  drv.letter = 'S';
  drv.open_cb = fs_open;
  drv.close_cb = fs_close;
  drv.read_cb = fs_read;
  drv.seek_cb = fs_seek;
  drv.tell_cb = fs_tell;
  lv_fs_drv_register(&drv);
  registered = true;
  return true;
}

}  // namespace assets
