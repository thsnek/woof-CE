#!/usr/bin/env bash
# Build persistent Velqi OS 0.2.1 QCOW2 disk image with Hybrid BIOS + UEFI GPT,
# modern graphical GRUB2 boot menu, A/B immutable OS slots, and separate persistent VELQI_DATA.
#
# Partition Layout (Hybrid GPT):
#   p1 (2 MiB, bios_grub):              BIOS Boot Partition for Legacy GRUB2
#   p2 (128 MiB, FAT32, VELQI_ESP):     UEFI System Partition (EFI/BOOT/BOOTX64.EFI + BOOTIA32.EFI)
#   p3 (2560 MiB, ext4, VELQI_SYS):     /boot/grub/grub.cfg, /slot_a, /slot_b, /SAVESPEC
#   p4 (rest, ext4, VELQI_DATA):        /velqisave (persistent user data) + /velqi-updates
set -euo pipefail

if [ $# -lt 2 ]; then
    echo "Usage: $0 <woof-build-dir> <output.qcow2> [disk_size_gb=6] [arch=x86_64]" >&2
    exit 1
fi

SRC_DIR="$1"
OUT_QCOW2="$2"
DISK_GB="${3:-6}"
ARCH="${4:-x86_64}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [ "$(id -u)" -ne 0 ]; then
    exec sudo -E "$0" "$@"
fi

VMLINUZ="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'vmlinuz' | head -n 1)"
INITRD="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'initrd.gz' | head -n 1)"
PUPSFS="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'puppy_velqi_*.sfs' | head -n 1)"
ZDRVSFS="$(find "$SRC_DIR" -maxdepth 2 -type f -name 'zdrv_velqi_*.sfs' | head -n 1)"

if [ -z "$VMLINUZ" ] || [ -z "$INITRD" ] || [ -z "$PUPSFS" ] || [ -z "$ZDRVSFS" ]; then
    echo "[make-qcow2] ERROR: Missing vmlinuz, initrd.gz, puppy_velqi_*.sfs, or zdrv_velqi_*.sfs in $SRC_DIR" >&2
    exit 1
fi

PUPSFS_NAME="$(basename "$PUPSFS")"
ZDRVSFS_NAME="$(basename "$ZDRVSFS")"
VERSION="$(echo "$PUPSFS_NAME" | sed -E 's/^puppy_velqi_(.+)\.sfs$/\1/')"

WORK="$(mktemp -d)"
RAW_IMG="${WORK}/velqi.raw"
MNT_ESP="${WORK}/mnt_esp"
MNT_SYS="${WORK}/mnt_sys"
MNT_DATA="${WORK}/mnt_data"
LOOP=""

cleanup() {
    set +e
    umount "$MNT_ESP" 2>/dev/null
    umount "$MNT_SYS" 2>/dev/null
    umount "$MNT_DATA" 2>/dev/null
    [ -n "${LOOP_P2:-}" ] && losetup -d "$LOOP_P2" 2>/dev/null
    [ -n "${LOOP_P3:-}" ] && losetup -d "$LOOP_P3" 2>/dev/null
    [ -n "${LOOP_P4:-}" ] && losetup -d "$LOOP_P4" 2>/dev/null
    [ -n "$LOOP" ] && losetup -d "$LOOP" 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

echo "[make-qcow2] Creating ${DISK_GB} GiB sparse hybrid BIOS+UEFI GPT disk (${ARCH})..."
truncate -s "${DISK_GB}G" "$RAW_IMG"

P4_END_MB=$((DISK_GB * 1024 - 1))
P4_SIZE_MB=$((P4_END_MB - 2691))

parted --script "$RAW_IMG" \
    mklabel gpt \
    mkpart primary 1MiB 3MiB \
    set 1 bios_grub on \
    mkpart ESP fat32 3MiB 131MiB \
    set 2 esp on \
    mkpart primary ext4 131MiB 2691MiB \
    mkpart primary ext4 2691MiB "${P4_END_MB}MiB"

LOOP="$(losetup -Pf --show "$RAW_IMG")"
partprobe "$LOOP" 2>/dev/null || partx -u "$LOOP" 2>/dev/null || true
sleep 0.5

LOOP_BASE="$(basename "$LOOP")"
for pnum in 1 2 3 4; do
    pnode="${LOOP}p${pnum}"
    if [ ! -b "$pnode" ] && [ -r "/sys/block/${LOOP_BASE}/${LOOP_BASE}p${pnum}/dev" ]; then
        IFS=: read -r maj min < "/sys/block/${LOOP_BASE}/${LOOP_BASE}p${pnum}/dev"
        mknod -m 660 "$pnode" b "$maj" "$min" 2>/dev/null || true
    fi
done

P2="${LOOP}p2"
P3="${LOOP}p3"
P4="${LOOP}p4"
LOOP_P2=""; LOOP_P3=""; LOOP_P4=""
if [ ! -b "$P2" ] || [ ! -b "$P3" ] || [ ! -b "$P4" ]; then
    LOOP_P2="$(losetup -f --show -o $((3 * 1024 * 1024)) --sizelimit $((128 * 1024 * 1024)) "$RAW_IMG")"
    LOOP_P3="$(losetup -f --show -o $((131 * 1024 * 1024)) --sizelimit $((2560 * 1024 * 1024)) "$RAW_IMG")"
    LOOP_P4="$(losetup -f --show -o $((2691 * 1024 * 1024)) --sizelimit $((P4_SIZE_MB * 1024 * 1024)) "$RAW_IMG")"
    P2="$LOOP_P2"; P3="$LOOP_P3"; P4="$LOOP_P4"
fi

echo "[make-qcow2] Formatting VELQI_ESP (${P2}), VELQI_SYS (${P3}), VELQI_DATA (${P4})..."
mkfs.vfat -F 32 -n "VELQI_ESP" "$P2" >/dev/null
mkfs.ext4 -q -F -b 4096 -m 0 -O ^64bit,^metadata_csum,^orphan_file -L "VELQI_SYS" "$P3" 2>/dev/null || \
    mkfs.ext4 -q -F -b 4096 -m 0 -O ^64bit,^metadata_csum -L "VELQI_SYS" "$P3"
mkfs.ext4 -q -F -b 4096 -m 1 -O ^64bit,^metadata_csum,^orphan_file -L "VELQI_DATA" "$P4" 2>/dev/null || \
    mkfs.ext4 -q -F -b 4096 -m 1 -O ^64bit,^metadata_csum -L "VELQI_DATA" "$P4"

mkdir -p "$MNT_ESP" "$MNT_SYS" "$MNT_DATA"
mount -o noatime "$P3" "$MNT_SYS"
mount -o noatime "$P4" "$MNT_DATA"

echo "[make-qcow2] Populating immutable A/B OS slots (slot_a + slot_b)..."
mkdir -p "$MNT_SYS/boot/grub/fonts" "$MNT_SYS/slot_a" "$MNT_SYS/slot_b"
for slot in slot_a slot_b; do
    cp -f "$VMLINUZ" "$MNT_SYS/${slot}/vmlinuz"
    cp -f "$INITRD" "$MNT_SYS/${slot}/initrd.gz"
    cp -f "$PUPSFS" "$MNT_SYS/${slot}/${PUPSFS_NAME}"
    cp -f "$ZDRVSFS" "$MNT_SYS/${slot}/${ZDRVSFS_NAME}"
    cat > "$MNT_SYS/${slot}/manifest.json" <<EOF
{
  "version": "${VERSION}",
  "arch": "${ARCH}",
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

DATA_UUID="$(blkid -s UUID -o value "$P4")"
cat > "$MNT_SYS/slot_a/SAVESPEC" <<EOF
SS_ID='${DATA_UUID}'
SS_DIR='/'
SS_MEDIA='atahd'
EOF
cp -f "$MNT_SYS/slot_a/SAVESPEC" "$MNT_SYS/slot_b/SAVESPEC"
cp -f "$MNT_SYS/slot_a/SAVESPEC" "$MNT_SYS/SAVESPEC"

mkdir -p \
    "$MNT_DATA/velqisave/root/Documents" \
    "$MNT_DATA/velqisave/root/Downloads" \
    "$MNT_DATA/velqisave/root/Pictures" \
    "$MNT_DATA/velqisave/root/Notes" \
    "$MNT_DATA/velqisave/opt/velqi/apps" \
    "$MNT_DATA/velqisave/usr/local/share/applications" \
    "$MNT_DATA/velqisave/var/lib/velqi" \
    "$MNT_DATA/velqi-updates"

touch "$MNT_DATA/velqisave/var/lib/velqi/needs-setup"

# Copy Velqi GRUB2 graphical splash & font
[ -f /usr/share/grub/unicode.pf2 ] && cp -f /usr/share/grub/unicode.pf2 "$MNT_SYS/boot/grub/fonts/" || true
if [ -f "${REPO_ROOT}/velqi/assets/boot/velqi-splash.png" ]; then
    cp -f "${REPO_ROOT}/velqi/assets/boot/velqi-splash.png" "$MNT_SYS/boot/grub/velqi-splash.png"
fi

cat > "$MNT_SYS/boot/grub/grub.cfg" <<EOF
set default="0"
set timeout=3
set menu_color_normal=white/black
set menu_color_highlight=black/light-gray

if loadfont /boot/grub/fonts/unicode.pf2 ; then
  set gfxmode=auto
  set gfxpayload=keep
  # Keep firmware and framebuffer geometry in sync on EFI.
  if [ "\$grub_platform" = "efi" ]; then
    insmod efi_gop
    set gfxmode=1280x800,auto
  else
    insmod all_video
  fi
  insmod gfxterm
  insmod png
  terminal_output gfxterm
  if [ -f /boot/grub/velqi-splash.png ]; then
    background_image /boot/grub/velqi-splash.png
  fi
fi

menuentry "Velqi OS ${VERSION} (${ARCH})" {
  search --no-floppy --label --set=root VELQI_SYS
  linux /slot_a/vmlinuz psubdir=/slot_a psave=${DATA_UUID}:/velqisave pfix=fsck,nocopy quiet loglevel=3 vt.global_cursor_default=0
  initrd /slot_a/initrd.gz
}

submenu "Advanced Options for Velqi OS ${VERSION}" {
  menuentry "Velqi OS ${VERSION} (Verbose Boot Logs)" {
    search --no-floppy --label --set=root VELQI_SYS
    linux /slot_a/vmlinuz psubdir=/slot_a psave=${DATA_UUID}:/velqisave pfix=fsck,nocopy loglevel=7
    initrd /slot_a/initrd.gz
  }
  menuentry "Velqi OS ${VERSION} (Safe Graphics Mode)" {
    search --no-floppy --label --set=root VELQI_SYS
    linux /slot_a/vmlinuz psubdir=/slot_a psave=${DATA_UUID}:/velqisave nomodeset pfix=nox
    initrd /slot_a/initrd.gz
  }
  menuentry "Velqi OS ${VERSION} (Recovery — RAM Only, No Save)" {
    search --no-floppy --label --set=root VELQI_SYS
    linux /slot_a/vmlinuz psubdir=/slot_a pfix=ram
    initrd /slot_a/initrd.gz
  }
  menuentry "Velqi OS ${VERSION} (Recovery Console)" {
    search --no-floppy --label --set=root VELQI_SYS
    linux /slot_a/vmlinuz psubdir=/slot_a pfix=ram,nox console=ttyS0,115200 console=tty0
    initrd /slot_a/initrd.gz
  }
  menuentry "Velqi OS ${VERSION} (Rollback — Previous System Slot B)" {
    search --no-floppy --label --set=root VELQI_SYS
    linux /slot_b/vmlinuz psubdir=/slot_b psave=${DATA_UUID}:/velqisave pfix=fsck,nocopy quiet loglevel=3
    initrd /slot_b/initrd.gz
  }
}
EOF

echo "[make-qcow2] Installing GRUB2 Legacy BIOS (i386-pc) + UEFI (x86_64-efi / i386-efi)..."
grub-install --target=i386-pc --boot-directory="$MNT_SYS/boot" --modules="part_gpt ext2 search search_label normal boot linux" "$LOOP" >/dev/null

# Populate UEFI removable bootloaders into FAT32 ESP using userspace mtools (no host vfat mount required!)
mkdir -p "$MNT_ESP/EFI/BOOT" "$MNT_ESP/boot/grub"
cat > "$MNT_ESP/boot/grub/grub.cfg" <<'EOF'
search --no-floppy --label --set=root VELQI_SYS
set prefix=($root)/boot/grub
configfile ($root)/boot/grub/grub.cfg
EOF
if [ -d /usr/lib/grub/x86_64-efi ]; then
    grub-mkstandalone --format=x86_64-efi --output="$MNT_ESP/EFI/BOOT/BOOTX64.EFI" \
        --modules="part_gpt part_msdos ext2 fat iso9660 search search_label configfile normal boot linux gfxterm gfxterm_background png efi_gop font" \
        "boot/grub/grub.cfg=$MNT_ESP/boot/grub/grub.cfg" >/dev/null
fi
if [ -d /usr/lib/grub/i386-efi ]; then
    grub-mkstandalone --format=i386-efi --output="$MNT_ESP/EFI/BOOT/BOOTIA32.EFI" \
        --modules="part_gpt part_msdos ext2 fat iso9660 search search_label configfile normal boot linux gfxterm gfxterm_background png efi_gop font" \
        "boot/grub/grub.cfg=$MNT_ESP/boot/grub/grub.cfg" >/dev/null
fi

mmd -i "$P2" ::/EFI ::/EFI/BOOT ::/boot ::/boot/grub
mcopy -i "$P2" "$MNT_ESP/boot/grub/grub.cfg" ::/boot/grub/grub.cfg
[ -f "$MNT_ESP/EFI/BOOT/BOOTX64.EFI" ] && mcopy -i "$P2" "$MNT_ESP/EFI/BOOT/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
[ -f "$MNT_ESP/EFI/BOOT/BOOTIA32.EFI" ] && mcopy -i "$P2" "$MNT_ESP/EFI/BOOT/BOOTIA32.EFI" ::/EFI/BOOT/BOOTIA32.EFI

sync
umount "$MNT_SYS" "$MNT_DATA"
[ -n "${LOOP_P2:-}" ] && { losetup -d "$LOOP_P2"; LOOP_P2=""; }
[ -n "${LOOP_P3:-}" ] && { losetup -d "$LOOP_P3"; LOOP_P3=""; }
[ -n "${LOOP_P4:-}" ] && { losetup -d "$LOOP_P4"; LOOP_P4=""; }
losetup -d "$LOOP"
LOOP=""

mkdir -p "$(dirname "$OUT_QCOW2")"
echo "[make-qcow2] Converting raw disk to optimized QCOW2: $OUT_QCOW2..."
qemu-img convert -f raw -O qcow2 -c -o compat=1.1,cluster_size=65536,lazy_refcounts=on "$RAW_IMG" "$OUT_QCOW2"
sha256sum "$OUT_QCOW2" > "${OUT_QCOW2}.sha256"
ls -lh "$OUT_QCOW2"
