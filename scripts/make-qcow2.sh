#!/usr/bin/env bash
# Build persistent Velqi OS QCOW2 disk image with A/B system slots & separate persistent data partition.
#
# Partition Layout (MBR):
#   p1 (512 MiB, ext4, label VELQI_SYS):
#       /boot/extlinux.conf  (Active slot + Rollback slot + Safe RAM mode)
#       /boot/active_slot    ("slot_a" or "slot_b")
#       /slot_a/             (vmlinuz, initrd.gz, puppy_velqi_*.sfs, zdrv_velqi_*.sfs, manifest.json)
#       /slot_b/             (initial mirror for verified rollback readiness)
#       /SAVESPEC            (directs Woof-CE initrd to VELQI_DATA:/velqisave)
#   p2 (rest of disk, ext4, label VELQI_DATA):
#       /velqisave/        (persistent overlayfs upper layer for user data, settings & Velqi OS Store apps)
#       /velqi-updates/      (staging area for signed system updates)
set -euo pipefail

if [ $# -lt 2 ]; then
    echo "Usage: $0 <woof-build-dir-or-iso-dir> <output.qcow2> [disk_size_gb=4]" >&2
    exit 1
fi

SRC_DIR="$1"
OUT_QCOW2="$2"
DISK_GB="${3:-4}"

if [ "$(id -u)" -ne 0 ]; then
    exec sudo -E "$0" "$@"
fi

VMLINUZ="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'vmlinuz' | head -n 1)"
INITRD="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'initrd.gz' | head -n 1)"
PUPSFS="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'puppy_velqi_*.sfs' | head -n 1)"
ZDRVSFS="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'zdrv_velqi_*.sfs' | head -n 1)"

if [ -z "$VMLINUZ" ] || [ -z "$INITRD" ] || [ -z "$PUPSFS" ] || [ -z "$ZDRVSFS" ]; then
    echo "[make-qcow2] ERROR: Missing vmlinuz, initrd.gz, puppy_velqi_*.sfs, or zdrv_velqi_*.sfs in $SRC_DIR" >&2
    ls -la "$SRC_DIR" >&2
    exit 1
fi

PUPSFS_NAME="$(basename "$PUPSFS")"
ZDRVSFS_NAME="$(basename "$ZDRVSFS")"
VERSION="$(echo "$PUPSFS_NAME" | sed -E 's/^puppy_velqi_(.+)\.sfs$/\1/')"

WORK="$(mktemp -d)"
RAW_IMG="${WORK}/velqi.raw"
MNT_SYS="${WORK}/mnt_sys"
MNT_DATA="${WORK}/mnt_data"
LOOP=""

cleanup() {
    set +e
    umount "$MNT_SYS" 2>/dev/null
    umount "$MNT_DATA" 2>/dev/null
    [ -n "$LOOP" ] && losetup -d "$LOOP" 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

echo "[make-qcow2] Creating ${DISK_GB} GiB sparse raw disk image..."
truncate -s "${DISK_GB}G" "$RAW_IMG"

parted --script "$RAW_IMG" \
    mklabel msdos \
    mkpart primary ext4 1MiB 513MiB \
    set 1 boot on \
    mkpart primary ext4 513MiB 100%

LOOP="$(losetup -Pf --show "$RAW_IMG")"
partprobe "$LOOP" 2>/dev/null || sleep 1

echo "[make-qcow2] Formatting VELQI_SYS (${LOOP}p1) and VELQI_DATA (${LOOP}p2)..."
mkfs.ext4 -q -F -b 4096 -m 0 -O ^64bit,^metadata_csum -L "VELQI_SYS" "${LOOP}p1"
mkfs.ext4 -q -F -b 4096 -m 1 -L "VELQI_DATA" "${LOOP}p2"

mkdir -p "$MNT_SYS" "$MNT_DATA"
mount -o noatime "${LOOP}p1" "$MNT_SYS"
mount -o noatime "${LOOP}p2" "$MNT_DATA"

echo "[make-qcow2] Installing EXTLINUX MBR bootloader..."
mkdir -p "$MNT_SYS/boot" "$MNT_SYS/slot_a" "$MNT_SYS/slot_b"
extlinux --install "$MNT_SYS/boot"
MBR_BIN=""
for cand in /usr/lib/EXTLINUX/mbr.bin /usr/lib/syslinux/mbr/mbr.bin /usr/share/syslinux/mbr.bin; do
    if [ -f "$cand" ]; then
        MBR_BIN="$cand"
        break
    fi
done
if [ -z "$MBR_BIN" ]; then
    echo "[make-qcow2] ERROR: Could not locate syslinux mbr.bin" >&2
    exit 1
fi
dd if="$MBR_BIN" of="$LOOP" bs=440 count=1 conv=notrunc status=none

echo "[make-qcow2] Populating A/B system slot_a (and initial rollback slot_b)..."
for slot in slot_a slot_b; do
    cp -f "$VMLINUZ" "$MNT_SYS/${slot}/vmlinuz"
    cp -f "$INITRD" "$MNT_SYS/${slot}/initrd.gz"
    cp -f "$PUPSFS" "$MNT_SYS/${slot}/${PUPSFS_NAME}"
    cp -f "$ZDRVSFS" "$MNT_SYS/${slot}/${ZDRVSFS_NAME}"
    cat > "$MNT_SYS/${slot}/manifest.json" <<EOF
{
  "version": "${VERSION}",
  "slot": "${slot}",
  "pupsfs": "${PUPSFS_NAME}",
  "zdrvsfs": "${ZDRVSFS_NAME}",
  "installed_at": "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
}
EOF
done

echo "slot_a" > "$MNT_SYS/boot/active_slot"
echo "slot_b" > "$MNT_SYS/boot/rollback_slot"
echo "good"   > "$MNT_SYS/boot/slot_a.state"
echo "good"   > "$MNT_SYS/boot/slot_b.state"

# SAVESPEC instructs Woof-CE initrd to mount persistent savefolder on VELQI_DATA (sda2)
DATA_UUID="$(blkid -s UUID -o value "${LOOP}p2")"
cat > "$MNT_SYS/slot_a/SAVESPEC" <<EOF
SS_ID='${DATA_UUID}'
SS_DIR='/'
SS_MEDIA='atahd'
EOF
cp -f "$MNT_SYS/slot_a/SAVESPEC" "$MNT_SYS/slot_b/SAVESPEC"
cp -f "$MNT_SYS/slot_a/SAVESPEC" "$MNT_SYS/SAVESPEC"

# Pre-create persistent savefolder skeleton on VELQI_DATA so persistence works on VERY FIRST BOOT!
mkdir -p \
    "$MNT_DATA/velqisave/root/Documents" \
    "$MNT_DATA/velqisave/root/Downloads" \
    "$MNT_DATA/velqisave/root/Pictures" \
    "$MNT_DATA/velqisave/root/Notes" \
    "$MNT_DATA/velqisave/opt/velqi/apps" \
    "$MNT_DATA/velqisave/usr/local/share/applications" \
    "$MNT_DATA/velqisave/var/lib/velqi" \
    "$MNT_DATA/velqi-updates"

# Copy Velqi OS splash if present in SRC_DIR
SPLASH_LINE=""
if [ -f "$SRC_DIR/boot/splash.png" ]; then
    cp -f "$SRC_DIR/boot/splash.png" "$MNT_SYS/boot/splash.png"
    SPLASH_LINE="MENU BACKGROUND splash.png"
fi

cat > "$MNT_SYS/boot/extlinux.conf" <<EOF
PROMPT 0
TIMEOUT 10
DEFAULT velqi_slot_a

MENU TITLE Velqi OS ${VERSION} Boot Manager
${SPLASH_LINE}

LABEL velqi_slot_a
    MENU LABEL Velqi OS ${VERSION} (Active - Slot A)
    LINUX /slot_a/vmlinuz
    INITRD /slot_a/initrd.gz
    APPEND psubdir=/slot_a psave=${DATA_UUID}:/velqisave pfix=fsck,nocopy quiet

LABEL velqi_slot_b
    MENU LABEL Velqi OS ${VERSION} (Rollback - Slot B)
    LINUX /slot_b/vmlinuz
    INITRD /slot_b/initrd.gz
    APPEND psubdir=/slot_b psave=${DATA_UUID}:/velqisave pfix=fsck,nocopy quiet

LABEL velqi_ram
    MENU LABEL Velqi OS ${VERSION} (Recovery - RAM Only, No Save)
    LINUX /slot_a/vmlinuz
    INITRD /slot_a/initrd.gz
    APPEND psubdir=/slot_a pfix=ram

LABEL velqi_console
    MENU LABEL Velqi OS ${VERSION} (Recovery - Console Only)
    LINUX /slot_a/vmlinuz
    INITRD /slot_a/initrd.gz
    APPEND psubdir=/slot_a pfix=ram,nox console=ttyS0,115200 console=tty0
EOF

sync
umount "$MNT_SYS"
umount "$MNT_DATA"
losetup -d "$LOOP"
LOOP=""

mkdir -p "$(dirname "$OUT_QCOW2")"
echo "[make-qcow2] Converting raw disk to optimized QCOW2 (64K clusters, lazy_refcounts): $OUT_QCOW2..."
qemu-img convert -f raw -O qcow2 -c -o compat=1.1,cluster_size=65536,lazy_refcounts=on "$RAW_IMG" "$OUT_QCOW2"
sha256sum "$OUT_QCOW2" > "${OUT_QCOW2}.sha256"

echo "[make-qcow2] Created persistent QCOW2 image:"
ls -lh "$OUT_QCOW2"
