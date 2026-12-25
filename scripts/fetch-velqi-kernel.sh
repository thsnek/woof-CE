#!/usr/bin/env bash
# Fetch official Woof-CE usrmerge huge kernel for Velqi OS 0.2.0 (x86_64 desktop or x86 VM/legacy).
# Preserves unmodified upstream kernels while trimming datacenter-only drivers.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARCH="x86_64"
OUT_DIR=""

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="$2"; shift 2 ;;
        *) OUT_DIR="$1"; shift ;;
    esac
done

CACHE_DIR="${VELQI_KERNEL_CACHE:-${REPO_ROOT}/local-repositories/velqi-kernel/${ARCH}}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/local-repositories/velqi-kernel/out-${ARCH}}"

if [ "$ARCH" = "x86_64" ]; then
    KERNEL_TAG="${VELQI_KERNEL_TAG:-Puppy-Kernel-6.18-x86_64-usrmerge/release-261224}"
    KERNEL_TARBALL="${VELQI_KERNEL_TARBALL:-huge-6.18.71-kernel-kit.tar.bz2}"
else
    # Note: Upstream Linux 6.18 x86 removed CONFIG_HIGHMEM64G (capping lowmem at ~853 MiB).
    # For >1 GiB RAM on 32-bit x86 hardware, build a 6.12 LTS PAE kernel via kernel-kit/configs_x86/DOTconfig-6.12.2-x86
    # and pass VELQI_KERNEL_URL or use the primary 64-bit x86_64 edition.
    KERNEL_TAG="${VELQI_KERNEL_TAG:-Puppy-Kernel-6.18-x86-usrmerge/release-261224}"
    KERNEL_TARBALL="${VELQI_KERNEL_TARBALL:-huge-6.18.71-kernel-kit.tar.bz2}"
fi

KERNEL_URL="${VELQI_KERNEL_URL:-https://github.com/puppylinux-woof-CE/woof-CE/releases/download/${KERNEL_TAG}/${KERNEL_TARBALL}}"
mkdir -p "$CACHE_DIR" "$OUT_DIR"

TRIMMED_TAR="${OUT_DIR}/huge-velqi-${ARCH}.tar.xz"
if [ -f "$TRIMMED_TAR" ] && [ "${VELQI_REBUILD_KERNEL:-0}" != "1" ]; then
    echo "[velqi-kernel] Using cached ${ARCH} kernel: $TRIMMED_TAR"
    ls -lh "$TRIMMED_TAR"
    exit 0
fi

RAW_TAR="${CACHE_DIR}/${KERNEL_TARBALL}"
if [ ! -f "$RAW_TAR" ]; then
    echo "[velqi-kernel] Downloading ${ARCH} kernel: $KERNEL_URL ..."
    curl -fL --retry 3 --connect-timeout 30 -o "${RAW_TAR}.tmp" "$KERNEL_URL"
    mv "${RAW_TAR}.tmp" "$RAW_TAR"
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "[velqi-kernel] Extracting raw huge kernel (${ARCH})..."
tar -xf "$RAW_TAR" -C "$WORK"

VMLINUZ="$(find "$WORK" -maxdepth 2 -type f -name 'vmlinuz-*' | head -n 1)"
MODS_SFS="$(find "$WORK" -maxdepth 2 -type f -name 'kernel-modules*.sfs' | head -n 1)"
[ -n "$VMLINUZ" ] && [ -n "$MODS_SFS" ] || { echo "[velqi-kernel] ERROR: Missing vmlinuz/kernel-modules*.sfs" >&2; exit 1; }

echo "[velqi-kernel] Unpacking kernel modules (${VMLINUZ##*/vmlinuz-})..."
unsquashfs -q -d "$WORK/zdrv" "$MODS_SFS"
MOD_ROOT="$(find "$WORK/zdrv" -type d -path '*/lib/modules/*' -maxdepth 4 | head -n 1)"
[ -n "$MOD_ROOT" ] || { echo "[velqi-kernel] ERROR: Missing lib/modules/<ver>" >&2; exit 1; }

# Strip datacenter/enterprise-only drivers on BOTH architectures.
# Desktop hardware drivers (Intel/AMD/Nouveau GPU, Wi-Fi, Ethernet, Bluetooth, NVMe/SATA/VirtIO,
# ALSA/HDA audio, USB, HID/touchpads, ACPI battery & sensors) are PRESERVED!
DATACENTER_STRIP=(
    kernel/drivers/infiniband
    kernel/drivers/isdn
    kernel/drivers/net/can
    kernel/drivers/net/hamradio
    kernel/drivers/net/ethernet/mellanox
    kernel/drivers/net/ethernet/chelsio
    kernel/drivers/net/ethernet/qlogic
    kernel/drivers/net/ethernet/cavium
    kernel/drivers/net/ethernet/pensando
    kernel/drivers/net/ethernet/sfc
    kernel/drivers/net/ethernet/netronome
    kernel/drivers/net/ethernet/fungible
    kernel/drivers/net/ethernet/huawei
    kernel/drivers/net/ethernet/cisco
    kernel/drivers/net/ethernet/brocade
    kernel/drivers/net/ethernet/emulex
    kernel/drivers/net/ethernet/myricom
    kernel/drivers/comedi
    kernel/drivers/atm
    kernel/drivers/fpga
    kernel/drivers/scsi/bfa
    kernel/drivers/scsi/qla2xxx
    kernel/drivers/scsi/qla4xxx
    kernel/drivers/scsi/lpfc
    kernel/drivers/scsi/bnx2fc
    kernel/drivers/scsi/csiostor
    kernel/drivers/scsi/be2iscsi
    kernel/drivers/scsi/cxgbi
    kernel/drivers/scsi/elx
    kernel/drivers/scsi/mpi3mr
    kernel/drivers/scsi/mpt3sas
    kernel/drivers/scsi/megaraid
    kernel/drivers/scsi/smartpqi
    kernel/drivers/scsi/aacraid
    kernel/drivers/target
    kernel/net/ceph
    kernel/net/tipc
    kernel/net/sctp
    kernel/net/batman-adv
    kernel/net/openvswitch
    kernel/fs/ceph
    kernel/fs/ocfs2
    kernel/fs/gfs2
    kernel/fs/dlm
    kernel/fs/nfsd
    kernel/fs/bcachefs
    kernel/fs/nilfs2
    kernel/fs/reiserfs
    kernel/fs/jfs
)

for dir in "${DATACENTER_STRIP[@]}"; do
    rm -rf "${MOD_ROOT}/${dir}"
done

if [ "$ARCH" = "x86" ]; then
    # Keep 32-bit VM/legacy edition leaner by trimming huge discrete GPU & DVB/staging bloat,
    # while KEEPING Wi-Fi, Bluetooth, Ethernet, audio, USB, storage, and VM/legacy video drivers!
    for dir in \
        kernel/drivers/gpu/drm/amd \
        kernel/drivers/gpu/drm/nouveau \
        kernel/drivers/gpu/drm/xe \
        kernel/drivers/media \
        kernel/drivers/staging \
        kernel/drivers/nfc \
        kernel/drivers/gnss \
        kernel/drivers/iio \
        kernel/drivers/firewire \
        kernel/drivers/thunderbolt \
        kernel/fs/xfs \
        kernel/fs/btrfs; do
        rm -rf "${MOD_ROOT}/${dir}"
    done
    rm -rf "$WORK/zdrv/lib/firmware" "$WORK/zdrv/usr/lib/firmware"
fi

REAL_KVER="$(basename "$MOD_ROOT")"
if [ -d "$WORK/zdrv/usr/lib/modules/$REAL_KVER" ]; then
    depmod -b "$WORK/zdrv/usr" "$REAL_KVER" 2>/dev/null || true
elif [ -d "$WORK/zdrv/lib/modules/$REAL_KVER" ]; then
    depmod -b "$WORK/zdrv" "$REAL_KVER" 2>/dev/null || true
fi

mkdir -p "$WORK/pkg"
cp -a "$VMLINUZ" "$WORK/pkg/vmlinuz-velqi-${ARCH}"
echo "[velqi-kernel] Packing kernel-modules-velqi-${ARCH}.sfs..."
mksquashfs "$WORK/zdrv" "$WORK/pkg/kernel-modules-velqi-${ARCH}.sfs" -comp zstd -Xcompression-level 15 -b 256K -no-exports -no-xattrs -no-progress

echo "[velqi-kernel] Creating $TRIMMED_TAR..."
tar -C "$WORK/pkg" -cf - . | xz -T0 -3 > "${TRIMMED_TAR}.tmp"
mv "${TRIMMED_TAR}.tmp" "$TRIMMED_TAR"
ls -lh "$WORK/pkg/vmlinuz-velqi-${ARCH}" "$WORK/pkg/kernel-modules-velqi-${ARCH}.sfs" "$TRIMMED_TAR"
