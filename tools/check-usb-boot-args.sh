#!/bin/bash
# CI: the USB image boots quietly (Gill(OS) logo, no kernel/systemd text): its boot entries carry
# "quiet". Checks the /boot partition (ext4/xfs) through a loop device at its offset.
#   sudo tools/check-usb-boot-args.sh IMAGE.raw
set -euo pipefail
img=$1
mnt=$(mktemp -d)
found=0
while read -r start size; do
  loop=$(losetup -f --show -o $((start * 512)) --sizelimit $((size * 512)) "$img")
  fs=$(blkid -o value -s TYPE "$loop" || true)
  if [ "$fs" = ext4 ] || [ "$fs" = xfs ]; then
    if mount -o ro "$loop" "$mnt" 2>/dev/null; then
      if ls "$mnt"/loader/entries/*.conf >/dev/null 2>&1; then
        grep -h '^options' "$mnt"/loader/entries/*.conf | head -3
        grep -q 'quiet' "$mnt"/loader/entries/*.conf && found=1
      fi
      umount "$mnt"
    fi
  fi
  losetup -d "$loop"
done < <(sfdisk -J "$img" | python3 -c '
import json, sys
for p in json.load(sys.stdin)["partitiontable"]["partitions"]:
    print(p["start"], p["size"])')
if [ "$found" = 1 ]; then echo "PASS: USB boots quietly (quiet in its boot entries)"; else echo "FAIL: no quiet in the USB boot entries"; exit 1; fi
