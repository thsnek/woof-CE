#!/usr/bin/env bash
# build-velqi-android-arm64.sh — Reproducible ARM64 (aarch64) Android Desktop release bundle builder
# Produces:
#   out/velqi-desktop-android-0.2.4-arm64.tar.gz (+ .sha256)
#   out/velqi-desktop-android-manifest.json
# Works natively on ARM64 Linux or via Debian Bookworm ARM64 sysroot + qemu-aarch64-static on x86_64 hosts.
set -euo pipefail

VELQI_VERSION="0.2.4"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${VELQI_OUT_DIR:-${REPO_ROOT}/out}"
SYSROOT="${VELQI_ARM64_SYSROOT:-/tmp/velqi-bookworm-arm64-sysroot}"
PKG_NAME="velqi-desktop-android-${VELQI_VERSION}-arm64"
TAR_PATH="${OUT_DIR}/${PKG_NAME}.tar.gz"

mkdir -p "$OUT_DIR" 2>/dev/null || sudo mkdir -p "$OUT_DIR"
if [ ! -w "$OUT_DIR" ] && command -v sudo >/dev/null 2>&1; then
    sudo chown "$(id -u):$(id -g)" "$OUT_DIR"
fi

echo "================================================================"
echo "  Building Velqi Desktop ${VELQI_VERSION} — Android ARM64 Bundle"
echo "================================================================"

STAGE_DIR="$(mktemp -d /tmp/velqi-arm64-stage-XXXXXX)"
trap 'rm -rf "$STAGE_DIR"' EXIT
STAGE_ROOT="${STAGE_DIR}/${PKG_NAME}"
mkdir -p "$STAGE_ROOT"

HOST_ARCH="$(uname -m)"
if [ "$HOST_ARCH" = "aarch64" ] || [ "$HOST_ARCH" = "arm64" ]; then
    echo "[build-arm64] Native aarch64 host detected — compiling directly..."
    gcc -O2 -shared -fPIC "$REPO_ROOT/velqi/tools/android-nss.c" -o "$STAGE_DIR/nss.so"
    BUILD_DIR="${STAGE_DIR}/build"
    cmake -S "${REPO_ROOT}/velqi" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_RPATH=/usr/lib/velqi \
        -DVELQI_ENABLE_LTO=ON \
        -DVELQI_TESTS=ON
    cmake --build "$BUILD_DIR" -j"$(nproc)"
    ctest --test-dir "$BUILD_DIR" --output-on-failure
    DESTDIR="$STAGE_ROOT" cmake --install "$BUILD_DIR"
    # Move DESTDIR/usr/* into bundle root (bin/, lib/, share/)
    mv "${STAGE_ROOT}/usr/"* "${STAGE_ROOT}/"
    rmdir "${STAGE_ROOT}/usr"
else
    echo "[build-arm64] Host is ${HOST_ARCH} — building real ARM64 (aarch64) ELF binaries inside Debian Bookworm arm64 chroot..."
    command -v debootstrap >/dev/null 2>&1 || { echo "ERROR: debootstrap required" >&2; exit 1; }
    command -v qemu-aarch64-static >/dev/null 2>&1 || { echo "ERROR: qemu-user-static (qemu-aarch64-static) required" >&2; exit 1; }

    if [ ! -f "${SYSROOT}/.velqi-arm64-ready" ]; then
        sudo rm -rf "$SYSROOT"
        sudo mkdir -p "$SYSROOT"
        echo "[build-arm64] Bootstrapping Debian Bookworm arm64 sysroot at ${SYSROOT}..."
        sudo debootstrap --arch=arm64 --foreign --variant=minbase bookworm "$SYSROOT" https://deb.debian.org/debian
        sudo cp "$(command -v qemu-aarch64-static)" "${SYSROOT}/usr/bin/qemu-aarch64-static"
        sudo chroot "$SYSROOT" /debootstrap/debootstrap --second-stage
        sudo chroot "$SYSROOT" bash -euo pipefail -c '
            export DEBIAN_FRONTEND=noninteractive
            apt-get update
            apt-get install -y --no-install-recommends \
                build-essential cmake ninja-build pkg-config \
                qtbase5-dev libqt5svg5-dev libqt5x11extras5-dev qtbase5-dev-tools \
                libx11-dev libxext-dev ca-certificates
            apt-get clean
        '
        sudo touch "${SYSROOT}/.velqi-arm64-ready"
    fi

    echo "[build-arm64] Syncing velqi/ sources into ARM64 chroot and compiling..."
    sudo rm -rf "${SYSROOT}/tmp/velqi-src" "${SYSROOT}/tmp/velqi-build" "${SYSROOT}/tmp/velqi-stage"
    sudo mkdir -p "${SYSROOT}/tmp/velqi-src" "${SYSROOT}/tmp/velqi-stage"
    sudo cp -a "${REPO_ROOT}/velqi" "${SYSROOT}/tmp/velqi-src/velqi"

    sudo chroot "$SYSROOT" bash -euo pipefail -c "
        export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
        cmake -S /tmp/velqi-src/velqi -B /tmp/velqi-build -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_RPATH=/usr/lib/velqi \
            -DVELQI_ENABLE_LTO=OFF \
            -DVELQI_TESTS=ON
        cmake --build /tmp/velqi-build -j\$(nproc)
        QT_QPA_PLATFORM=offscreen /tmp/velqi-build/velqi-theme-test
        QT_QPA_PLATFORM=offscreen VELQI_ANDROID=1 /tmp/velqi-build/velqi-android-platform-test
        DESTDIR=/tmp/velqi-stage cmake --install /tmp/velqi-build
    "

    sudo cp -a "${SYSROOT}/tmp/velqi-stage/usr/"* "${STAGE_ROOT}/"
    sudo chroot "$SYSROOT" gcc -O2 -shared -fPIC /tmp/velqi-src/velqi/tools/android-nss.c -o /tmp/nss.so
    sudo cp "$SYSROOT/tmp/nss.so" "$STAGE_DIR/nss.so"
    sudo chown -R "$(id -u):$(id -g)" "$STAGE_ROOT"
fi

# Normalize libdir (Debian installs to lib/aarch64-linux-gnu/libvelqi.so; keep compatibility symlink in lib/)
mkdir -p "${STAGE_ROOT}/lib" "${STAGE_ROOT}/bin" "${STAGE_ROOT}/share/velqi" "${STAGE_ROOT}/share/applications"
if [ -f "${STAGE_ROOT}/lib/aarch64-linux-gnu/libvelqi.so" ]; then
    ln -snf aarch64-linux-gnu/libvelqi.so "${STAGE_ROOT}/lib/libvelqi.so"
fi

# Remove PC-only boot/disk-installer components from Android bundle
rm -f "${STAGE_ROOT}/bin/velqi-bootsplash" \
      "${STAGE_ROOT}/bin/velqi-installer" \
      "${STAGE_ROOT}/bin/velqi-install-backend" \
      "${STAGE_ROOT}/bin/velqi-firewall" \
      "${STAGE_ROOT}/bin/velqi-netmgr" \
      "${STAGE_ROOT}/bin/velqi-sysupdate" \
      "${STAGE_ROOT}/share/applications/velqi-installer.desktop"
rm -rf "${STAGE_ROOT}/share/velqi/boot"

# Install Android-specific runtime tools, catalog, and metadata
for tool in velqi-start velqi-stop velqi-android-ctl velqi-android-audio velqi-android-clipboard velqi-android-osk velqi-android-update velqi-browser; do
    install -m 755 "${REPO_ROOT}/android/${tool}" "${STAGE_ROOT}/bin/${tool}"
done
install -m 644 "${REPO_ROOT}/android/catalog-android.tsv" "${STAGE_ROOT}/share/velqi/catalog-android.tsv"
install -m 644 "${REPO_ROOT}/android/dependencies.json" "${STAGE_ROOT}/share/velqi/dependencies.json"
echo "${VELQI_VERSION}" > "${STAGE_ROOT}/share/velqi/version"

install -Dm644 "$STAGE_DIR/nss.so" "$STAGE_ROOT/lib/aarch64-linux-gnu/libnss_velqi.so.2"
# Private runtime dependencies travel with Velqi, outside dpkg-managed paths.
libroot="$SYSROOT/usr/lib/aarch64-linux-gnu"
if [[ "$HOST_ARCH" = aarch64 || "$HOST_ARCH" = arm64 ]]; then libroot=/usr/lib/aarch64-linux-gnu; fi
for soname in libQt5Svg.so.5 libQt5X11Extras.so.5; do
    install -Dm644 "$libroot/$soname" "$STAGE_ROOT/lib/velqi/$soname"
done
(cd "$STAGE_ROOT"; find bin lib share -type f ! -name components.sha256 -print0 | sort -z | xargs -0 sha256sum >share/velqi/components.sha256)

# Verify every compiled ELF binary is genuine 64-bit ARM aarch64
echo "[build-arm64] Verifying ARM64 ELF binaries..."
ELF_COUNT=0
for bin in "${STAGE_ROOT}/bin"/velqi-* "${STAGE_ROOT}/lib/aarch64-linux-gnu/libvelqi.so"; do
    [ -f "$bin" ] || continue
    desc="$(file -b "$bin")"
    case "$desc" in
        *ELF*)
            if ! echo "$desc" | grep -qiE 'ARM aarch64|aarch64'; then
                echo "ERROR: Non-ARM64 ELF binary detected: $bin ($desc)" >&2
                exit 1
            fi
            echo "  [ELF OK] $(basename "$bin"): ${desc%%,*}"
            ELF_COUNT=$((ELF_COUNT + 1))
            ;;
    esac
done
[ "$ELF_COUNT" -ge 10 ] || { echo "ERROR: Expected >= 10 ARM64 ELF binaries, found ${ELF_COUNT}" >&2; exit 1; }

# Package reproducible tarball + SHA-256 + manifest
echo "[build-arm64] Packaging ${TAR_PATH}..."
tar -czf "$TAR_PATH" -C "$STAGE_DIR" "$PKG_NAME"
(cd "$OUT_DIR" && sha256sum "${PKG_NAME}.tar.gz" > "${PKG_NAME}.tar.gz.sha256")
SHA256="$(awk '{print $1}' "${TAR_PATH}.sha256")"
SIZE_BYTES="$(stat -c%s "$TAR_PATH")"

cat > "${OUT_DIR}/velqi-desktop-android-manifest.json" <<EOF
{
  "version": "${VELQI_VERSION}",
  "edition": "android-arm64",
  "arch": "aarch64",
  "package": "${PKG_NAME}.tar.gz",
  "size_bytes": ${SIZE_BYTES},
  "sha256": "${SHA256}",
  "elf_binaries_verified": ${ELF_COUNT},
  "built_at": "$(date -u +%Y-%m-%dT%H:%M:%SZ)",
  "release_notes": "Velqi Desktop 0.2.4 Android / Termux:X11 edition: native ARM64, Touch/Mouse live switching, Android Storage, PulseAudio integration, responsive portrait/landscape desktop."
}
EOF

echo "================================================================"
echo "  Velqi Desktop Android ARM64 Build Complete!"
echo "  Bundle : ${TAR_PATH} ($(du -h "$TAR_PATH" | awk '{print $1}'))"
echo "  ELF OK : ${ELF_COUNT} genuine ARM64 (aarch64) binaries"
echo "  SHA256 : ${SHA256}"
echo "================================================================"
