// Registers LVGL file-system driver 'S', which is how assets.cpp reads the card.
//
// There are two implementations, and they are the only part of asset loading that
// differs between the station and the host renderer:
//   assets_fs.cpp           the microSD slot, through the board layer
//   test/host/lv_fs_host.cpp a directory on the build machine
// Everything above this line -- the manifest check, the font loader, the image
// container -- is the same code in both, so `test/host/build.sh` exercises the real
// loading path rather than a stand-in for it.
#pragma once

namespace assets {

// False if there is nothing to read from, which on the station means no card mounted.
bool register_fs();

}  // namespace assets
