# 2026-12-05 -- SD card wiped for the station

Destructive change applied to a live device. Approved by the user before any write.

## Device

`/dev/mmcblk0`, 14.8 GB microSD, in this PC's internal MMC reader (not the display).

## What was on it

A bootable Raspberry Pi OS install, not a blank card:

| Partition | Size | FS | Label | Contents |
|---|---|---|---|---|
| `mmcblk0p1` | 43.2 MB | vfat | `boot` | Raspbian firmware, `issue.txt` dated 2018-06-27 (pi-gen stage2), last written Aug 2018 |
| `mmcblk0p2` | 14.8 GB | ext4 | `rootfs` | the Pi root filesystem |

The user was shown this table and chose "wipe it -- it's a spare" over stopping or
imaging it first. No backup was taken, at their instruction.

## What was done

1. `udisksctl unmount -b /dev/mmcblk0p1`.
2. `org.freedesktop.UDisks2.Block.Format("dos")` on `block_devices/mmcblk0`, over
   gdbus. There is no sudo on this machine and the account is not in the `disk` group,
   so udisks/polkit is the only route to the block device.

## Outcome: partly done

The wipe itself succeeded -- the partition table and both partitions are gone, and the
card now reports no `PTTYPE` and no filesystem. **The Pi install is unrecoverable.**

The new table was *not* created. udisks returned `Error synchronizing after initial
wipe: Timed out waiting for object` because the kernel kept a stale `/dev/mmcblk0p2`
node (reporting a nonsense 2.4 GB) from the table that had just been removed.
`Block.Rescan`, a second `Format`, and `Partition.Delete` on the stale node all failed
the same way; the last reported `Failed to get existing partitions on the device:
Invalid argument`, which confirms the table really is gone.

Clearing a stale partition node needs a partition-table re-read, which needs root. The
fix that does not: physically remove and reinsert the card. The user was asked to do
that.

## Still to do

A single FAT32 partition, then `tools/sdcard.sh <mount>` and
`tools/sdcard.sh --check <mount>`. Tracked in `OPEN.md` Q-006.

## Gotcha worth keeping

Wiping a partition table through udisks leaves the kernel holding the old partition
nodes, and every subsequent udisks call on that disk fails with "Timed out waiting for
object" until they are cleared. Without root, reinsert the card.

## Resolution (same day)

**The card was fine. udisks was the problem.** The user reformatted it themselves and
reinserted it: DOS table, one 14.8 GB FAT32 partition labelled `WEATHER`. A write test
(write a file, `sync`, read it back) passed, and the card was empty.

So the earlier suspicion that the card was failing or counterfeit was wrong. What
actually happened is that `org.freedesktop.UDisks2.Block.Format` fails on this card in
this reader with `Error synchronizing after initial wipe: Timed out waiting for object`
-- for a `dos` table and for a plain `vfat` filesystem alike, i.e. at the wipe step,
before any table is written. It also leaves a phantom partition node behind
(`mmcblk0p2`, start 8388864, size 5036289 sectors, a nonsense 2.4 GB) that survived a
physical remove-and-reinsert, which is what made it look like the card was not holding
writes. The diagnostic script written for this
(`fixcard.sh`, in the session scratchpad, not kept) was never needed.

Assets written and verified:

```
tools/sdcard.sh /run/media/zodiak/WEATHER        -> copied 38 files (680K)
tools/sdcard.sh --check /run/media/zodiak/WEATHER -> card matches firmware/assets
```

Also cross-checked against `firmware/src/assets_manifest.h` -- all 38 files match on
both size and CRC32, which is the check the firmware itself runs at boot, so the card
will be accepted rather than rejected. Card unmounted cleanly and ready to go back into
the display.
