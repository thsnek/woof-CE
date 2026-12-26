#!/usr/bin/env bash
# Reproducible end-to-end Velqi OS 0.2.1 build script (multi-arch: x86_64 primary + x86 legacy)
# Produces hybrid Legacy BIOS + UEFI GRUB2 bootable ISO and persistent A/B GPT QCOW2 images.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARCH="x86_64"

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="$2"; shift 2 ;;
        *) echo "Usage: $0 [--arch x86_64|x86]" >&2; exit 1 ;;
    esac
done

case "$ARCH" in
    x86_64|amd64) ARCH="x86_64"; DISTRO_DIR="woof-distro/x86_64/debian/velqi" ;;
    x86|i686|i386) ARCH="x86"; DISTRO_DIR="woof-distro/x86/debian/velqi" ;;
    *) echo "[build-velqi] ERROR: Unsupported architecture '$ARCH' (use x86_64 or x86)" >&2; exit 1 ;;
esac

OUT_DIR="${REPO_ROOT}/out"
# shellcheck source=/dev/null
. "${REPO_ROOT}/${DISTRO_DIR}/DISTRO_SPECS"

echo "================================================================"
echo "  Building ${DISTRO_NAME} ${DISTRO_VERSION} (${ARCH})"
echo "================================================================"

if [ "$(id -u)" -ne 0 ]; then
    exec sudo -E "$0" --arch "$ARCH"
fi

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

if [ "$(readlink -f /bin/sh)" != "/usr/bin/bash" ] && [ "$(readlink -f /bin/sh)" != "/bin/bash" ]; then
    echo "dash dash/sh boolean false" | debconf-set-selections
    DEBIAN_FRONTEND=noninteractive dpkg-reconfigure dash
fi
[ -e /bin/ash ] || ln -s /bin/bash /bin/ash

# 1. Fetch & prepare official Woof-CE huge kernel for target arch
KERNEL_OUT="${REPO_ROOT}/local-repositories/velqi-kernel/out-${ARCH}"
"${REPO_ROOT}/scripts/fetch-velqi-kernel.sh" --arch "$ARCH" "$KERNEL_OUT"

# 2. Ensure Velqi GRUB2 splash PNG exists
if [ ! -f "${REPO_ROOT}/velqi/assets/boot/velqi-splash.png" ]; then
    python3 "${REPO_ROOT}/scripts/make-grub-splash.py" "${REPO_ROOT}/velqi/assets/boot/velqi-splash.png"
fi

# 3. Stage Velqi OS native source tree for target petbuild
echo "[build-velqi] Staging Velqi OS native source tree for ${ARCH} petbuild..."
mkdir -p "${REPO_ROOT}/petbuild-sources/velqi-desktop"
tar -C "${REPO_ROOT}" -cf "${REPO_ROOT}/petbuild-sources/velqi-desktop/velqi-src.tar" velqi

# 4. Run merge2out non-interactively
ln -sfn "${REPO_ROOT}/local-repositories" "${REPO_ROOT}/../local-repositories"
echo "[build-velqi] Running merge2out (${DISTRO_DIR})..."
cd "${REPO_ROOT}"
export GITHUB_ACTIONS=1
yes "" | ./merge2out "${DISTRO_DIR}" || true

MERGED_WOOF_OUT="$(ls -1d "${REPO_ROOT}"/../woof-out_*_${ARCH}_debian_velqi 2>/dev/null | head -n 1 || true)"
if [ -z "$MERGED_WOOF_OUT" ] || [ ! -d "$MERGED_WOOF_OUT" ]; then
    MERGED_WOOF_OUT="$(ls -1dt "${REPO_ROOT}"/../woof-out_*_velqi | head -n 1)"
fi
[ -d "$MERGED_WOOF_OUT" ] || { echo "[build-velqi] ERROR: merge2out did not produce woof-out for ${ARCH}" >&2; exit 1; }

WORK_MOUNT=""
WORK_IMG=""
WOOF_OUT="$MERGED_WOOF_OUT"
PETBUILD_OUT_REAL="${REPO_ROOT}/petbuild-output-${ARCH}"
mkdir -p "$PETBUILD_OUT_REAL"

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
    echo "[build-velqi] Host root is overlayfs; provisioning 12G ext4 loopback workspace..."
    WORK_IMG="/tmp/velqi-woof-work-${ARCH}.ext4"
    WORK_MOUNT="/mnt/velqi-woof-work-${ARCH}"
    mkdir -p "$WORK_MOUNT"
    mountpoint -q "$WORK_MOUNT" && umount -l "$WORK_MOUNT" 2>/dev/null || true
    rm -f "$WORK_IMG"
    truncate -s 12G "$WORK_IMG"
    mkfs.ext4 -q -F "$WORK_IMG"
    mount -o loop "$WORK_IMG" "$WORK_MOUNT"
    mkdir -p "${WORK_MOUNT}/woof-out" "${WORK_MOUNT}/petbuild-output"
    ln -sfn "${REPO_ROOT}/local-repositories" "${WORK_MOUNT}/local-repositories"
    cp -a "${MERGED_WOOF_OUT}/." "${WORK_MOUNT}/woof-out/"
    WOOF_OUT="${WORK_MOUNT}/woof-out"
    PETBUILD_OUT_REAL="${WORK_MOUNT}/petbuild-output"
fi

chown -R root:root "$WOOF_OUT"
cp -f "${REPO_ROOT}/${DISTRO_DIR}/support/rootfs-packages.conf" "${WOOF_OUT}/support/rootfs-packages.conf"

# Stage target huge kernel
mkdir -p "${WOOF_OUT}/kernel-kit/output"
rm -f "${WOOF_OUT}/kernel-kit/output/"*.tar.*
cp -f "${KERNEL_OUT}/huge-velqi-${ARCH}.tar.xz" "${WOOF_OUT}/kernel-kit/output/"

# Stage petbuild caches (keep petbuild-output per-arch so x86_64 and x86 never collide!)
rm -rf "${WOOF_OUT}/petbuild-sources" "${WOOF_OUT}/petbuild-cache" "${WOOF_OUT}/petbuild-output"
ln -sfn "${REPO_ROOT}/petbuild-sources" "${WOOF_OUT}/petbuild-sources"
mkdir -p "${REPO_ROOT}/petbuild-cache-${ARCH}"
ln -sfn "${REPO_ROOT}/petbuild-cache-${ARCH}" "${WOOF_OUT}/petbuild-cache"
ln -sfn "$PETBUILD_OUT_REAL" "${WOOF_OUT}/petbuild-output"

VELQI_SRC_HASH="$(sha256sum "${REPO_ROOT}/petbuild-sources/velqi-desktop/velqi-src.tar" | awk '{print $1}')"
echo "# src_hash=${VELQI_SRC_HASH} arch=${ARCH}" >> "${WOOF_OUT}/rootfs-petbuilds/velqi-desktop/petbuild"

# Stage unmodified VirtIO storage modules into userspace initrd (zero kernel changes!)
echo "[build-velqi] Staging VirtIO storage modules & fast-boot patches into initrd..."
VIRTIO_STAGE="${WOOF_OUT}/initrd-progs/0initrd/lib/modules/virtio"
mkdir -p "$VIRTIO_STAGE"
ZDRV_TMP="$(mktemp -d)"
tar -xf "${KERNEL_OUT}/huge-velqi-${ARCH}.tar.xz" -C "$ZDRV_TMP"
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

txt = txt.replace('[ "$PMEDIA" = "cd" ] && LOOK_SAVE="yes"',
                  '[ "$PMEDIA" = "cd" ] && [ "$PRAMONLY" != "yes" ] && LOOK_SAVE="yes"')
txt = txt.replace('while [ "$LOOK_PUP" -a "$P_PART" = "" ] || [ "$LOOK_SAVE" -a "$SAVEPART" = "" ];do',
                  'while [ "$LOOK_PUP" -a "$P_PART" = "" ] || [ "$LOOK_SAVE" -a "$SAVEPART" = "" -a "$PRAMONLY" != "yes" ];do\n  if [ "$P_PART" != "" ] && [ "$SAVEPART" = "" ] && ! grep -qv "^sr" /tmp/ALLDRVS0 2>/dev/null; then break; fi')
txt = txt.replace('[ $RAMSIZE -le 1048576 ] && return 0', '[ $RAMSIZE -le 1572864 ] && return 0')

open(path, "w").write(txt)
PYEOF
fi

# 5. Run Woof-CE stages: 0setup -> 1download -> 2createpackages -> 3builddistro
cd "$WOOF_OUT"
export HOME=/root
export XDG_CONFIG_HOME=/root/.config

echo "[build-velqi] Stage 1/4: 0setup (${ARCH})..."
printf '\n\n\n\n\n' | ./0setup

echo "[build-velqi] Stage 2/4: 1download (${ARCH})..."
printf '\n\n\n\n\n' | ./1download

echo "[build-velqi] Stage 3/4: 2createpackages (${ARCH})..."
printf '\n\n\n\n\n' | ./2createpackages

echo "[build-velqi] Stage 4/4: 3builddistro (${ARCH})..."
./3builddistro release

BUILD_DIR="${WOOF_OUT}/sandbox3/build"
INITRD_BYTES="$(stat -c %s "${BUILD_DIR}/initrd.gz" 2>/dev/null || echo 0)"
[ "$INITRD_BYTES" -ge 500000 ] || { echo "[build-velqi] ERROR: initrd.gz too small (${INITRD_BYTES} bytes)" >&2; exit 1; }

# 6. Repack modern Velqi-branded Hybrid BIOS + UEFI GRUB2 ISO (with Velqi logo, Normal + Advanced Options)
FINAL_ISO="${OUT_DIR}/velqi-${DISTRO_VERSION}-${ARCH}.iso"
FINAL_QCOW2="${OUT_DIR}/velqi-${DISTRO_VERSION}-${ARCH}.qcow2"

echo "[build-velqi] Building hybrid Legacy BIOS + UEFI GRUB2 ISO: ${FINAL_ISO}..."
ISO_STAGE="$(mktemp -d)"
mkdir -p "${ISO_STAGE}/boot/grub/fonts"
cp -f "${BUILD_DIR}/vmlinuz" \
      "${BUILD_DIR}/initrd.gz" \
      "${BUILD_DIR}/puppy_velqi_"*.sfs \
      "${BUILD_DIR}/zdrv_velqi_"*.sfs \
      "${ISO_STAGE}/"
[ -f /usr/share/grub/unicode.pf2 ] && cp -f /usr/share/grub/unicode.pf2 "${ISO_STAGE}/boot/grub/fonts/" || true
cp -f "${REPO_ROOT}/velqi/assets/boot/velqi-splash.png" "${ISO_STAGE}/boot/grub/velqi-splash.png"

cat > "${ISO_STAGE}/boot/grub/grub.cfg" <<EOF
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

menuentry "Velqi OS ${DISTRO_VERSION} (${ARCH})" {
  linux /vmlinuz pmedia=cd pfix=ram quiet loglevel=3 vt.global_cursor_default=0
  initrd /initrd.gz
}

submenu "Advanced Options for Velqi OS ${DISTRO_VERSION}" {
  menuentry "Velqi OS ${DISTRO_VERSION} (Verbose Boot Logs)" {
    linux /vmlinuz pmedia=cd pfix=ram loglevel=7
    initrd /initrd.gz
  }
  menuentry "Velqi OS ${DISTRO_VERSION} (Safe Graphics Mode)" {
    linux /vmlinuz pmedia=cd pfix=ram,nox nomodeset
    initrd /initrd.gz
  }
  menuentry "Velqi OS ${DISTRO_VERSION} (RAM Only — Copy SFS to RAM)" {
    linux /vmlinuz pmedia=cd pfix=ram,copy quiet loglevel=3
    initrd /initrd.gz
  }
  menuentry "Velqi OS ${DISTRO_VERSION} (Recovery Console)" {
    linux /vmlinuz pmedia=cd pfix=ram,nox console=ttyS0,115200 console=tty0
    initrd /initrd.gz
  }
}
EOF

grub-mkrescue -o "$FINAL_ISO" "$ISO_STAGE" -- -volid "VELQI_${DISTRO_VERSION//./_}" >/dev/null 2>&1
rm -rf "$ISO_STAGE"
sha256sum "$FINAL_ISO" > "${FINAL_ISO}.sha256"

# Copy individual bootable artifacts (for GitHub Releases & A/B OTA updates)
mkdir -p "${OUT_DIR}/artifacts-${ARCH}"
cp -f "${BUILD_DIR}/vmlinuz" \
      "${BUILD_DIR}/initrd.gz" \
      "${BUILD_DIR}/puppy_velqi_"*.sfs \
      "${BUILD_DIR}/zdrv_velqi_"*.sfs \
      "${OUT_DIR}/artifacts-${ARCH}/"

echo "[build-velqi] Building persistent Hybrid BIOS+UEFI A/B QCOW2 image..."
"${REPO_ROOT}/scripts/make-qcow2.sh" "$BUILD_DIR" "$FINAL_QCOW2" 6 "$ARCH"

echo "================================================================"
echo "  Velqi OS ${DISTRO_VERSION} (${ARCH}) Build Complete!"
echo "================================================================"
ls -lh "$FINAL_ISO" "$FINAL_QCOW2" "${OUT_DIR}/artifacts-${ARCH}/"
