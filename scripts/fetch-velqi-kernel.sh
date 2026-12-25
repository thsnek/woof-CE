#!/usr/bin/env bash
# Fetch official Woof-CE 32-bit x86 usrmerge huge kernel and trim bare-metal bloat
# for Velqi OS (QEMU & Vectras VM optimized).
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CACHE_DIR="${VELQI_KERNEL_CACHE:-${REPO_ROOT}/local-repositories/velqi-kernel}"
OUT_DIR="${1:-${REPO_ROOT}/local-repositories/velqi-kernel/out}"

# Official Woof-CE 32-bit x86 usrmerge huge kernel release
KERNEL_TAG="${VELQI_KERNEL_TAG:-Puppy-Kernel-6.18-x86-usrmerge/release-261224}"
KERNEL_TARBALL="${VELQI_KERNEL_TARBALL:-huge-6.18.71-kernel-kit.tar.bz2}"
KERNEL_URL="${VELQI_KERNEL_URL:-https://github.com/puppylinux-woof-CE/woof-CE/releases/download/${KERNEL_TAG}/${KERNEL_TARBALL}}"

mkdir -p "$CACHE_DIR" "$OUT_DIR"

TRIMMED_TAR="${OUT_DIR}/huge-velqi-x86.tar.xz"
if [ -f "$TRIMMED_TAR" ] && [ "${VELQI_REBUILD_KERNEL:-0}" != "1" ]; then
    echo "[velqi-kernel] Using cached trimmed kernel: $TRIMMED_TAR"
    ls -lh "$TRIMMED_TAR"
    exit 0
fi

RAW_TAR="${CACHE_DIR}/${KERNEL_TARBALL}"
if [ ! -f "$RAW_TAR" ]; then
    echo "[velqi-kernel] Downloading $KERNEL_URL ..."
    curl -fL --retry 3 --connect-timeout 30 -o "${RAW_TAR}.tmp" "$KERNEL_URL"
    mv "${RAW_TAR}.tmp" "$RAW_TAR"
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "[velqi-kernel] Extracting raw huge kernel..."
tar -xf "$RAW_TAR" -C "$WORK"

VMLINUZ="$(find "$WORK" -maxdepth 2 -type f -name 'vmlinuz-*' | head -n 1)"
MODS_SFS="$(find "$WORK" -maxdepth 2 -type f -name 'kernel-modules*.sfs' | head -n 1)"

if [ -z "$VMLINUZ" ] || [ -z "$MODS_SFS" ]; then
    echo "[velqi-kernel] ERROR: Could not locate vmlinuz or kernel-modules*.sfs in $RAW_TAR" >&2
    exit 1
fi

KVER="${VMLINUZ##*/vmlinuz-}"
echo "[velqi-kernel] Kernel version: $KVER"
echo "[velqi-kernel] Unpacking kernel modules for VM-focused trimming..."
unsquashfs -q -d "$WORK/zdrv" "$MODS_SFS"

MOD_ROOT="$(find "$WORK/zdrv" -type d -path '*/lib/modules/*' -maxdepth 4 | head -n 1)"
if [ -z "$MOD_ROOT" ]; then
    echo "[velqi-kernel] ERROR: Could not find lib/modules/<ver> in $MODS_SFS" >&2
    exit 1
fi

echo "[velqi-kernel] Stripping bare-metal bloat (keeping QEMU/Vectras VM video, net, audio, storage, USB/HID, FS)..."
# Remove huge bare-metal-only GPU, WiFi, media, infiniband, staging, bluetooth, radio drivers
for dir in \
    kernel/drivers/gpu/drm/amd \
    kernel/drivers/gpu/drm/nouveau \
    kernel/drivers/gpu/drm/i915 \
    kernel/drivers/gpu/drm/xe \
    kernel/drivers/gpu/drm/radeon \
    kernel/drivers/gpu/drm/mgag200 \
    kernel/drivers/gpu/drm/ast \
    kernel/drivers/infiniband \
    kernel/drivers/media \
    kernel/drivers/net/wireless \
    kernel/drivers/net/ethernet/mellanox \
    kernel/drivers/net/ethernet/chelsio \
    kernel/drivers/net/ethernet/qlogic \
    kernel/drivers/net/ethernet/broadcom \
    kernel/drivers/net/ethernet/marvell \
    kernel/drivers/net/ethernet/cavium \
    kernel/drivers/net/ethernet/pensando \
    kernel/drivers/net/ethernet/sfc \
    kernel/drivers/net/ethernet/netronome \
    kernel/drivers/net/ethernet/fungible \
    kernel/drivers/net/ethernet/huawei \
    kernel/drivers/net/ethernet/cisco \
    kernel/drivers/net/ethernet/brocade \
    kernel/drivers/net/ethernet/emulex \
    kernel/drivers/net/ethernet/myricom \
    kernel/drivers/net/can \
    kernel/drivers/net/wwan \
    kernel/drivers/net/hamradio \
    kernel/drivers/bluetooth \
    kernel/drivers/isdn \
    kernel/drivers/staging \
    kernel/drivers/nfc \
    kernel/drivers/gnss \
    kernel/drivers/iio \
    kernel/drivers/comedi \
    kernel/drivers/atm \
    kernel/drivers/firewire \
    kernel/drivers/thunderbolt \
    kernel/drivers/fpga \
    kernel/drivers/scsi/bfa \
    kernel/drivers/scsi/qla2xxx \
    kernel/drivers/scsi/qla4xxx \
    kernel/drivers/scsi/lpfc \
    kernel/drivers/scsi/bnx2fc \
    kernel/drivers/scsi/csiostor \
    kernel/drivers/scsi/be2iscsi \
    kernel/drivers/scsi/cxgbi \
    kernel/drivers/scsi/elx \
    kernel/drivers/scsi/mpi3mr \
    kernel/drivers/scsi/mpt3sas \
    kernel/drivers/scsi/megaraid \
    kernel/drivers/scsi/smartpqi \
    kernel/drivers/scsi/aacraid \
    kernel/drivers/target \
    kernel/net/bluetooth \
    kernel/net/wireless \
    kernel/net/mac80211 \
    kernel/net/ceph \
    kernel/net/tipc \
    kernel/net/sctp \
    kernel/net/batman-adv \
    kernel/net/openvswitch \
    kernel/fs/ceph \
    kernel/fs/ocfs2 \
    kernel/fs/gfs2 \
    kernel/fs/dlm \
    kernel/fs/cifs \
    kernel/fs/smb \
    kernel/fs/nfs \
    kernel/fs/nfsd \
    kernel/fs/9p \
    kernel/fs/btrfs \
    kernel/fs/xfs \
    kernel/fs/jfs \
    kernel/fs/reiserfs \
    kernel/fs/nilfs2 \
    kernel/fs/bcachefs
do
    rm -rf "${MOD_ROOT}/${dir}"
done

# Strip non-essential bare-metal firmware inside zdrv if any exists
rm -rf "$WORK/zdrv/lib/firmware" "$WORK/zdrv/usr/lib/firmware"

# Regenerate module dependency tables cleanly
REAL_KVER="$(basename "$MOD_ROOT")"
if [ -d "$WORK/zdrv/usr/lib/modules/$REAL_KVER" ]; then
    depmod -b "$WORK/zdrv/usr" "$REAL_KVER" 2>/dev/null || true
elif [ -d "$WORK/zdrv/lib/modules/$REAL_KVER" ]; then
    depmod -b "$WORK/zdrv" "$REAL_KVER" 2>/dev/null || true
fi

mkdir -p "$WORK/pkg"
cp -a "$VMLINUZ" "$WORK/pkg/vmlinuz-velqi-x86"
echo "[velqi-kernel] Packing trimmed kernel-modules-velqi-x86.sfs with XZ x86 BCJ..."
mksquashfs "$WORK/zdrv" "$WORK/pkg/kernel-modules-velqi-x86.sfs" -comp xz -Xbcj x86 -b 1024K -no-exports -no-xattrs -no-progress

# Create tarball matching Woof-CE huge_kernel.sh naming (huge-<KERNEL_VERSION>.tar.xz)
echo "[velqi-kernel] Creating $TRIMMED_TAR..."
tar -C "$WORK/pkg" -cf - . | xz -T0 -6 > "${TRIMMED_TAR}.tmp"
mv "${TRIMMED_TAR}.tmp" "$TRIMMED_TAR"

echo "[velqi-kernel] Done! Trimmed huge kernel package:"
ls -lh "$WORK/pkg/vmlinuz-velqi-x86" "$WORK/pkg/kernel-modules-velqi-x86.sfs" "$TRIMMED_TAR"
