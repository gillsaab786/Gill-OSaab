#!/bin/bash
# Shrink the USB image's btrfs system partition to what it uses + headroom, and cut the image file
# there (bootc-image-builder makes it ~2x the system size). gosaab-grow-usb grows it back to fill
# the stick on the first start.   sudo tools/shrink-usb-image.sh IMAGE.raw [HEADROOM_GIB]
# Works on the last partition through a loop device at its offset (no partition device nodes needed).
set -euo pipefail
img=$1 headroom=${2:-2}
GIB=$((1024 * 1024 * 1024))
read -r num start size < <(sfdisk -J "$img" | python3 -c '
import json, sys
parts = json.load(sys.stdin)["partitiontable"]["partitions"]
last = max(parts, key=lambda p: p["start"])
print(parts.index(last) + 1, last["start"], last["size"])')
mnt=$(mktemp -d)
loop=$(losetup -f --show -o $(( start * 512 )) --sizelimit $(( size * 512 )) "$img")
trap 'umount "$mnt" 2>/dev/null || true; losetup -d "$loop" 2>/dev/null || true' EXIT
[ "$(blkid -o value -s TYPE "$loop")" = btrfs ] || { echo "last partition isn't btrfs; not shrinking"; exit 0; }
mount "$loop" "$mnt"
used=$(btrfs filesystem usage -b "$mnt" | awk '/^ *Used:/ {print $2; exit}')
target=$(( (used + headroom * GIB + GIB - 1) / GIB * GIB ))
echo "system: $(( used / 1048576 )) MiB used, partition $(( size / 2048 )) MiB -> $(( target / 1048576 )) MiB"
if [ "$target" -ge $(( size * 512 )) ]; then echo "already small"; exit 0; fi
btrfs filesystem resize "$target" "$mnt"
umount "$mnt"
losetup -d "$loop"
trap - EXIT
sectors=$(( target / 512 + 2048 ))  # 1 MiB slack past the filesystem
# Rewrite the whole GPT for the smaller file (same disk and partition IDs, new last partition size):
# just truncating would leave the backup table past the end and the primary one invalid.
tbl=$(mktemp)
sfdisk -d "$img" | python3 -c '
import sys
num, sectors = int(sys.argv[1]), sys.argv[2]
parts = 0
for line in sys.stdin:
    if line.startswith("last-lba:"):
        continue
    if "start=" in line:
        parts += 1
        if parts == num:
            line = ", ".join(f"size={sectors}" if f.strip().startswith("size=") else f.strip()
                             for f in line.split(":", 1)[1].split(","))
            line = sys.argv[3] + " : " + line + "\n"
    sys.stdout.write(line)' "$num" "$sectors" "${img}${num}" > "$tbl"
truncate -s $(( (start + sectors) * 512 + 2 * 1048576 )) "$img"
sfdisk -q --no-reread --force "$img" < "$tbl"
rm -f "$tbl"
sfdisk -d "$img" | grep -q '^label: gpt' || { echo "partition table isn't GPT after shrinking"; exit 1; }
sfdisk --verify "$img"
sfdisk -l "$img" | tail -n +1 | grep -v '^$'
# check it still mounts and the system is all there
loop=$(losetup -f --show -o $(( start * 512 )) --sizelimit $(( sectors * 512 )) "$img")
btrfs check --readonly "$loop"
mount -o ro "$loop" "$mnt"
find "$mnt" -maxdepth 3 -name ostree -print -quit | grep -q . || { echo "no ostree in the shrunk image"; umount "$mnt"; losetup -d "$loop"; exit 1; }
df -h "$mnt" | tail -1
umount "$mnt"
losetup -d "$loop"
echo "image now $(( $(stat -c %s "$img") / 1048576 )) MiB"
