#!/usr/bin/env bash
# Reproducible end-to-end Velqi OS build script (32-bit x86 ISO + persistent QCOW2)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DISTRO_DIR="woof-distro/x86/debian/velqi"
OUT_DIR="${REPO_ROOT}/out"

# Read version from DISTRO_SPECS
# shellcheck source=/dev/null
. "${REPO_ROOT}/${DISTRO_DIR}/DISTRO_SPECS"

echo "================================================================"
echo "  Building ${DISTRO_NAME} ${DISTRO_VERSION} (${DISTRO_TARGETARCH})"
echo "================================================================"

if [ "$(id -u)" -ne 0 ]; then
    exec sudo -E "$0" "$@"
fi

# 1. Ensure Woof-CE host prerequisites are configured (bash as /bin/sh, /bin/ash, vercmp)
mkdir -p "${REPO_ROOT}/local-repositories" "${REPO_ROOT}/petbuild-sources" "${REPO_ROOT}/petbuild-cache" "${REPO_ROOT}/petbuild-output" "$OUT_DIR"

if [ ! -x /usr/local/bin/vercmp ]; then
    echo "[build-velqi] Compiling vercmp helper..."
    if [ ! -f "${REPO_ROOT}/local-repositories/vercmp" ]; then
        curl -fL https://raw.githubusercontent.com/puppylinux-woof-CE/initrd_progs/master/pkg/w_apps_static/w_apps/vercmp.c \
            | gcc -x c -O2 -o "${REPO_ROOT}/local-repositories/vercmp" -
    fi
    install -m 755 "${REPO_ROOT}/local-repositories/vercmp" /usr/local/bin/vercmp
fi

install -D -m 644 "${REPO_ROOT}/woof-code/rootfs-skeleton/usr/local/petget/categories.dat" /usr/local/petget/categories.dat

# Woof-CE scripts expect /bin/sh -> bash and /bin/ash -> bash
if [ "$(readlink -f /bin/sh)" != "/usr/bin/bash" ] && [ "$(readlink -f /bin/sh)" != "/bin/bash" ]; then
    echo "dash dash/sh boolean false" | debconf-set-selections
    DEBIAN_FRONTEND=noninteractive dpkg-reconfigure dash
fi
[ -e /bin/ash ] || ln -s /bin/bash /bin/ash

# 2. Fetch & trim the Velqi OS 32-bit x86 huge kernel
KERNEL_OUT="${REPO_ROOT}/local-repositories/velqi-kernel/out"
"${REPO_ROOT}/scripts/fetch-velqi-kernel.sh" "$KERNEL_OUT"

# 3. Stage Velqi OS source tarball into petbuild-sources for 32-bit petbuild
echo "[build-velqi] Staging Velqi OS native source tree for 32-bit petbuild..."
mkdir -p "${REPO_ROOT}/petbuild-sources/velqi-desktop"
tar -C "${REPO_ROOT}" -cf "${REPO_ROOT}/petbuild-sources/velqi-desktop/velqi-src.tar" velqi

# 4. Run merge2out non-interactively
ln -sfn "${REPO_ROOT}/local-repositories" "${REPO_ROOT}/../local-repositories"
echo "[build-velqi] Running merge2out..."
cd "${REPO_ROOT}"
export GITHUB_ACTIONS=1
yes "" | ./merge2out "${DISTRO_DIR}" || true

MERGED_WOOF_OUT="$(ls -1d "${REPO_ROOT}"/../woof-out_*_velqi | head -n 1)"
if [ ! -d "$MERGED_WOOF_OUT" ]; then
    echo "[build-velqi] ERROR: merge2out did not produce woof-out_*_velqi" >&2
    exit 1
fi

# Handle containerized/overlayfs hosts: petbuilds.sh needs upperdir & workdir on a real ext4/tmpfs filesystem.
WORK_MOUNT=""
WORK_IMG=""
WOOF_OUT="$MERGED_WOOF_OUT"
PETBUILD_OUT_REAL="${REPO_ROOT}/petbuild-output"

cleanup_work() {
    set +e
    if [ -n "$WORK_MOUNT" ] && mountpoint -q "$WORK_MOUNT"; then
        umount -l "$WORK_MOUNT" 2>/dev/null
    fi
    [ -n "$WORK_IMG" ] && rm -f "$WORK_IMG"
}
trap cleanup_work EXIT

PARENT_FS="$(stat -f -c %T "${REPO_ROOT}/..")"
if [ "$PARENT_FS" = "overlayfs" ]; then
    echo "[build-velqi] Host root is overlayfs; provisioning ext4 loopback workspace for Woof-CE petbuilds..."
    WORK_IMG="/tmp/velqi-woof-work.ext4"
    WORK_MOUNT="/mnt/velqi-woof-work"
    mkdir -p "$WORK_MOUNT"
    if mountpoint -q "$WORK_MOUNT"; then
        umount -l "$WORK_MOUNT" 2>/dev/null || true
    fi
    rm -f "$WORK_IMG"
    truncate -s 8G "$WORK_IMG"
    mkfs.ext4 -q -F "$WORK_IMG"
    mount -o loop "$WORK_IMG" "$WORK_MOUNT"
    mkdir -p "${WORK_MOUNT}/woof-out" "${WORK_MOUNT}/petbuild-output"
    ln -sfn "${REPO_ROOT}/local-repositories" "${WORK_MOUNT}/local-repositories"
    cp -a "${MERGED_WOOF_OUT}/." "${WORK_MOUNT}/woof-out/"
    WOOF_OUT="${WORK_MOUNT}/woof-out"
    PETBUILD_OUT_REAL="${WORK_MOUNT}/petbuild-output"
fi

chown -R root:root "$WOOF_OUT"

# Copy Velqi OS rootfs-packages.conf (disabling legacy Puppy packages)
cp -f "${REPO_ROOT}/${DISTRO_DIR}/support/rootfs-packages.conf" "${WOOF_OUT}/support/rootfs-packages.conf"

# Stage trimmed huge kernel into woof-out/kernel-kit/output/
mkdir -p "${WOOF_OUT}/kernel-kit/output"
cp -f "${KERNEL_OUT}/huge-velqi-x86.tar.xz" "${WOOF_OUT}/kernel-kit/output/"

# Stage petbuild caches into woof-out (keep petbuild-output on same FS as sandbox3 for overlayfs)
rm -rf "${WOOF_OUT}/petbuild-sources" "${WOOF_OUT}/petbuild-cache" "${WOOF_OUT}/petbuild-output"
ln -sfn "${REPO_ROOT}/petbuild-sources" "${WOOF_OUT}/petbuild-sources"
ln -sfn "${REPO_ROOT}/petbuild-cache" "${WOOF_OUT}/petbuild-cache"
mkdir -p "${WOOF_OUT}/petbuild-output"
if [ -d "$PETBUILD_OUT_REAL" ] && [ "$PETBUILD_OUT_REAL" != "${WOOF_OUT}/petbuild-output" ]; then
    rm -rf "${WOOF_OUT}/petbuild-output"
    ln -sfn "$PETBUILD_OUT_REAL" "${WOOF_OUT}/petbuild-output"
fi

# Ensure velqi-desktop petbuild rebuilds whenever velqi/ sources change
VELQI_SRC_HASH="$(sha256sum "${REPO_ROOT}/petbuild-sources/velqi-desktop/velqi-src.tar" | awk '{print $1}')"
echo "# src_hash=${VELQI_SRC_HASH}" >> "${WOOF_OUT}/rootfs-petbuilds/velqi-desktop/petbuild"

# Stage existing unmodified VirtIO storage modules into userspace initrd (zero kernel changes!)
# Enables native -drive if=virtio and virtio-scsi booting in QEMU & Vectras VM.
echo "[build-velqi] Staging VirtIO storage modules and fast-boot patches into initrd..."
VIRTIO_STAGE="${WOOF_OUT}/initrd-progs/0initrd/lib/modules/virtio"
mkdir -p "$VIRTIO_STAGE"
ZDRV_TMP="$(mktemp -d)"
tar -xf "${KERNEL_OUT}/huge-velqi-x86.tar.xz" -C "$ZDRV_TMP"
ZDRV_SFS="$(find "$ZDRV_TMP" -maxdepth 2 -name 'kernel-modules*.sfs' | head -n 1)"
if [ -n "$ZDRV_SFS" ]; then
    unsquashfs -q -d "$ZDRV_TMP/mods" "$ZDRV_SFS" \
        'usr/lib/modules/*/kernel/drivers/virtio' \
        'usr/lib/modules/*/kernel/drivers/block/virtio_blk.ko' \
        'usr/lib/modules/*/kernel/drivers/scsi/virtio_scsi.ko' \
        'lib/modules/*/kernel/drivers/virtio' \
        'lib/modules/*/kernel/drivers/block/virtio_blk.ko' \
        'lib/modules/*/kernel/drivers/scsi/virtio_scsi.ko' 2>/dev/null || true
    STAGED_COUNT=0
    for m in virtio.ko virtio_ring.ko virtio_pci_legacy_dev.ko virtio_pci_modern_dev.ko virtio_pci.ko virtio_blk.ko virtio_scsi.ko; do
        FOUND="$(find "$ZDRV_TMP/mods" -type f -name "$m" | head -n 1)"
        if [ -n "$FOUND" ]; then
            cp -f "$FOUND" "${VIRTIO_STAGE}/${m}"
            STAGED_COUNT=$((STAGED_COUNT + 1))
        fi
    done
    echo "[build-velqi] Staged ${STAGED_COUNT}/7 VirtIO storage modules into initrd."
fi
rm -rf "$ZDRV_TMP"

INIT_SCRIPT="${WOOF_OUT}/initrd-progs/0initrd/init"
if [ -f "$INIT_SCRIPT" ]; then
    python3 - "$INIT_SCRIPT" <<'PYEOF'
import sys
path = sys.argv[1]
txt = open(path, "r", errors="replace").read()

# 1. Load staged VirtIO storage modules early before get_part_info (if present)
virtio_hook = '''# Velqi: Load staged VirtIO storage modules early for QEMU/Vectras VirtIO disk boot
if [ -d /lib/modules/virtio ]; then
 _V_LOADED=0
 for _vm in virtio_ring.ko virtio.ko virtio_pci_legacy_dev.ko virtio_pci_modern_dev.ko virtio_pci.ko virtio_blk.ko virtio_scsi.ko; do
  if [ -f "/lib/modules/virtio/${_vm}" ]; then
   insmod "/lib/modules/virtio/${_vm}" 2>/dev/null && _V_LOADED=1 || true
  fi
 done
 [ "$_V_LOADED" -eq 1 ] && [ -e /sys/bus/virtio/devices/virtio0 ] && sleep 1
fi
'''
if "Velqi: Load staged VirtIO" not in txt:
    anchor = "\nget_part_info\n"
    if anchor in txt:
        txt = txt.replace(anchor, "\n" + virtio_hook + anchor, 1)

# 2. Avoid wasting 5x slow-storage retries waiting for a non-existent save partition on pfix=ram / CD-only live boots
old_look = '[ "$PMEDIA" = "cd" ] && LOOK_SAVE="yes"'
new_look = '[ "$PMEDIA" = "cd" ] && [ "$PRAMONLY" != "yes" ] && LOOK_SAVE="yes"'
txt = txt.replace(old_look, new_look)

old_while = 'while [ "$LOOK_PUP" -a "$P_PART" = "" ] || [ "$LOOK_SAVE" -a "$SAVEPART" = "" ];do'
new_while = 'while [ "$LOOK_PUP" -a "$P_PART" = "" ] || [ "$LOOK_SAVE" -a "$SAVEPART" = "" -a "$PRAMONLY" != "yes" ];do\n  if [ "$P_PART" != "" ] && [ "$SAVEPART" = "" ] && ! grep -qv "^sr" /tmp/ALLDRVS0 2>/dev/null; then break; fi'
txt = txt.replace(old_while, new_while)

# 3. Avoid copying full SFS into RAM when RAM <= 1.5 GiB (1572864 KiB)
txt = txt.replace('[ $RAMSIZE -le 1048576 ] && return 0', '[ $RAMSIZE -le 1572864 ] && return 0')

open(path, "w").write(txt)
PYEOF
fi

# Reduce ISO bootloader timeout for faster unattended cold boots while preserving menu access
for cfg in "${WOOF_OUT}/boot/grub/menu.lst" "${WOOF_OUT}/boot/isolinux/isolinux.cfg"; do
    if [ -f "$cfg" ]; then
        sed -i -E 's/^timeout[[:space:]]+[0-9]+/timeout 2/i' "$cfg" || true
    fi
done

# 5. Run Woof-CE stages: 0setup -> 1download -> 2createpackages -> 3builddistro
cd "$WOOF_OUT"
export HOME=/root
export XDG_CONFIG_HOME=/root/.config

echo "[build-velqi] Stage 1/4: 0setup..."
printf '\n\n\n\n\n' | ./0setup

echo "[build-velqi] Stage 2/4: 1download..."
printf '\n\n\n\n\n' | ./1download

echo "[build-velqi] Stage 3/4: 2createpackages..."
printf '\n\n\n\n\n' | ./2createpackages

echo "[build-velqi] Stage 4/4: 3builddistro..."
./3builddistro release

# Verify initrd.gz was built properly (cpio required)
INITRD_BYTES="$(stat -c %s "${WOOF_OUT}/sandbox3/build/initrd.gz" 2>/dev/null || echo 0)"
if [ "$INITRD_BYTES" -lt 500000 ]; then
    echo "[build-velqi] ERROR: initrd.gz is too small (${INITRD_BYTES} bytes); check that cpio is installed." >&2
    exit 1
fi

# 6. Collect ISO and generate persistent A/B QCOW2
WOOF_OUTPUT_DIR="$(ls -1d "${WOOF_OUT}"/woof-output-* | head -n 1)"
ISO_FILE="$(ls -1 "${WOOF_OUTPUT_DIR}"/*.iso | head -n 1)"
FINAL_ISO="${OUT_DIR}/velqi-${DISTRO_VERSION}-x86.iso"
FINAL_QCOW2="${OUT_DIR}/velqi-${DISTRO_VERSION}-x86.qcow2"

cp -f "$ISO_FILE" "$FINAL_ISO"
sha256sum "$FINAL_ISO" > "${FINAL_ISO}.sha256"

# Copy individual bootable artifacts (for GitHub Releases & A/B OTA updates)
mkdir -p "${OUT_DIR}/artifacts"
cp -f "${WOOF_OUT}/sandbox3/build/vmlinuz" \
      "${WOOF_OUT}/sandbox3/build/initrd.gz" \
      "${WOOF_OUT}/sandbox3/build/puppy_velqi_"*.sfs \
      "${WOOF_OUT}/sandbox3/build/zdrv_velqi_"*.sfs \
      "${OUT_DIR}/artifacts/"

echo "[build-velqi] Building persistent A/B QCOW2 image..."
"${REPO_ROOT}/scripts/make-qcow2.sh" "${WOOF_OUT}/sandbox3/build" "$FINAL_QCOW2" 4

echo "================================================================"
echo "  Velqi OS ${DISTRO_VERSION} Build Complete!"
echo "================================================================"
ls -lh "$FINAL_ISO" "$FINAL_QCOW2" "${OUT_DIR}/artifacts/"
