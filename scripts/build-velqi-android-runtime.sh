#!/usr/bin/env bash
# build-velqi-android-runtime.sh — Builds the downloadable ARM64 Linux runtime tarball
# for the standalone Velqi Desktop Android APK (dev.velqios.desktop).
#
# Output:
#   out/velqi-android-runtime-0.2.4-arm64.tar.gz (+ .sha256)
#   out/velqi-android-apk-manifest.json
#
# Contents:
#   - Minimal Debian 12 Bookworm ARM64 rootfs (no systemd, no kernel/initramfs)
#   - TigerVNC X11 server (Xtigervnc — full Xorg DDX + dynamic RandR SetDesktopSize + local AF_UNIX)
#   - Openbox window manager + Qt5 runtime + Fonts + Mesa/software fallback
#   - PulseAudio daemon (configured to stream 48kHz stereo S16LE over AF_UNIX to Android AudioTrack)
#   - Firefox ESR default browser + lightweight utilities (jq, curl, xclip, xinput, unzip, p7zip)
#   - Shared Velqi Desktop 0.2.4 ARM64 binaries (reusing out/velqi-desktop-android-0.2.4-arm64.tar.gz)
#   - /usr/bin/velqi-apk-session entrypoint (launched by PRoot inside dev.velqios.desktop)
set -euo pipefail

VELQI_VERSION="0.2.4"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${VELQI_OUT_DIR:-${REPO_ROOT}/out}"
SYSROOT_BASE="${VELQI_ARM64_RUNTIME_ROOT:-/tmp/velqi-android-apk-rootfs}"
DESKTOP_BUNDLE="${OUT_DIR}/velqi-desktop-android-${VELQI_VERSION}-arm64.tar.gz"
RUNTIME_NAME="velqi-android-runtime-${VELQI_VERSION}-arm64"
RUNTIME_TAR="${OUT_DIR}/${RUNTIME_NAME}.tar.gz"

mkdir -p "$OUT_DIR" 2>/dev/null || sudo mkdir -p "$OUT_DIR"
if [ ! -w "$OUT_DIR" ] && command -v sudo >/dev/null 2>&1; then
    sudo chown "$(id -u):$(id -g)" "$OUT_DIR"
fi

# Ensure shared ARM64 Velqi Desktop bundle is up to date
if [ ! -f "$DESKTOP_BUNDLE" ] || [ "${VELQI_REBUILD_DESKTOP:-0}" = "1" ]; then
    "${REPO_ROOT}/scripts/build-velqi-android-arm64.sh"
fi

echo "================================================================"
echo "  Building Velqi Desktop ${VELQI_VERSION} — Standalone APK ARM64 Runtime"
echo "================================================================"

command -v debootstrap >/dev/null 2>&1 || { echo "ERROR: debootstrap required" >&2; exit 1; }
command -v qemu-aarch64-static >/dev/null 2>&1 || { echo "ERROR: qemu-aarch64-static required" >&2; exit 1; }

if [ ! -f "${SYSROOT_BASE}/.velqi-runtime-ready" ] || [ "${VELQI_CLEAN_ROOTFS:-0}" = "1" ]; then
    if [ "${VELQI_CLEAN_ROOTFS:-0}" = "1" ] || [ ! -f "${SYSROOT_BASE}/etc/debian_version" ]; then
        sudo rm -rf "$SYSROOT_BASE"
        sudo mkdir -p "$SYSROOT_BASE"
        echo "[runtime-arm64] Bootstrapping clean Debian 12 Bookworm arm64 rootfs..."
        sudo debootstrap --arch=arm64 --foreign --variant=minbase bookworm "$SYSROOT_BASE" https://deb.debian.org/debian
        sudo cp "$(command -v qemu-aarch64-static)" "${SYSROOT_BASE}/usr/bin/qemu-aarch64-static"
        sudo chroot "$SYSROOT_BASE" /debootstrap/debootstrap --second-stage
    else
        echo "[runtime-arm64] Resuming existing Debian 12 arm64 rootfs at ${SYSROOT_BASE}..."
        sudo cp -f "$(command -v qemu-aarch64-static)" "${SYSROOT_BASE}/usr/bin/qemu-aarch64-static"
    fi

    echo "[runtime-arm64] Installing Xtigervnc, Openbox, Qt5 runtime, PulseAudio, Firefox ESR, and tools..."
    sudo chroot "$SYSROOT_BASE" bash -euo pipefail -c '
        export DEBIAN_FRONTEND=noninteractive
        dpkg --configure -a || true
        apt-get update
        apt-get install -y -f --no-install-recommends \
            ca-certificates openssl curl jq bash coreutils procps psmisc \
            openbox tigervnc-standalone-server tigervnc-tools x11-xserver-utils \
            x11-utils xinput xclip xauth dbus-x11 \
            libqt5widgets5 libqt5gui5 libqt5core5a libqt5network5 libqt5svg5 libqt5x11extras5 \
            qt5-gtk-platformtheme fonts-dejavu-core fonts-liberation \
            pulseaudio pulseaudio-utils alsa-utils \
            firefox-esr librsvg2-common shared-mime-info hicolor-icon-theme adwaita-icon-theme x11-xkb-utils fontconfig desktop-file-utils gnome-mines gnome-sudoku gnome-2048 \
            zip unzip tar gzip xz-utils p7zip-full \
            mesa-utils libgl1-mesa-dri libegl1
        update-mime-database /usr/share/mime
        update-desktop-database /usr/share/applications
        fc-cache -f
        mkdir -p /etc/firefox-esr
        echo "pref(\"browser.startup.homepage\", \"about:home\");" > /etc/firefox-esr/zz-velqi.js
        # Trim caches and docs to keep downloadable runtime compact
        apt-get clean
        rm -rf /var/lib/apt/lists/* /usr/share/doc/* /usr/share/man/* /usr/share/info/* /tmp/*
    '
    sudo touch "${SYSROOT_BASE}/.velqi-runtime-ready"
fi

echo "[runtime-arm64] Installing shared Velqi Desktop ${VELQI_VERSION} ARM64 binaries..."
STAGE_TMP="$(mktemp -d /tmp/velqi-rt-overlay-XXXXXX)"
trap 'rm -rf "$STAGE_TMP"' EXIT
tar -xzf "$DESKTOP_BUNDLE" -C "$STAGE_TMP"
BUNDLE_DIR="${STAGE_TMP}/velqi-desktop-android-${VELQI_VERSION}-arm64"

sudo cp -a "${BUNDLE_DIR}/bin/." "${SYSROOT_BASE}/usr/bin/"
sudo cp -a "${BUNDLE_DIR}/lib/." "${SYSROOT_BASE}/usr/lib/"
sudo cp -a "${BUNDLE_DIR}/share/." "${SYSROOT_BASE}/usr/share/"
sudo mkdir -p "${SYSROOT_BASE}/etc/velqi" "${SYSROOT_BASE}/run/velqi" "${SYSROOT_BASE}/tmp"
sudo chmod 1777 "${SYSROOT_BASE}/tmp"
echo "standalone-apk" | sudo tee "${SYSROOT_BASE}/etc/velqi/android-runtime" >/dev/null
echo "${VELQI_VERSION}" | sudo tee "${SYSROOT_BASE}/etc/velqi/version" >/dev/null

# Install standalone APK session entrypoint inside rootfs (/usr/bin/velqi-apk-session)
sudo tee "${SYSROOT_BASE}/usr/bin/velqi-apk-session" >/dev/null <<'EOSESSION'
#!/usr/bin/env bash
# velqi-apk-session — Launches embedded Xtigervnc (AF_UNIX), PulseAudio PCM bridge, Openbox, and Velqi Shell
set -euo pipefail

export VELQI_ANDROID=1
export VELQI_STANDALONE_APK=1
export VELQI_RUNTIME=standalone-apk
export VELQI_HOST_IPC_DIR="/run/velqi/host-ipc"
export HOME="${HOME:-/root}"
export USER="${USER:-root}"
export PATH="/usr/local/bin:/usr/bin:/bin"
export XDG_RUNTIME_DIR="/tmp/velqi-xdg"
export XDG_CONFIG_HOME="${HOME}/.config"
export XDG_DATA_HOME="${HOME}/.local/share"
export QT_QPA_PLATFORM="xcb"
export QT_X11_NO_MITSHM=1
export MOZ_FAKE_NO_SANDBOX=1
export DISPLAY=":0"

mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/velqi" "$XDG_DATA_HOME" /run/velqi/host-ipc /tmp/.X11-unix
chmod 700 "$XDG_RUNTIME_DIR"
chmod 1777 /tmp/.X11-unix

GEOM="${VELQI_GEOMETRY:-1280x800}"
SCALE="${VELQI_SCALE:-1.0}"
export QT_SCALE_FACTOR="$SCALE"
[ "${VELQI_RENDERER:-software}" = "software" ] && export LIBGL_ALWAYS_SOFTWARE=1

VNC_SOCK="/run/velqi/x11.sock"
AUDIO_SOCK="/run/velqi/audio.sock"
rm -f "$VNC_SOCK" "$AUDIO_SOCK" /tmp/.X0-lock /tmp/.X11-unix/X0

cleanup() {
    kill "${SHELL_PID:-}" "${OB_PID:-}" "${PA_PID:-}" "${XVNC_PID:-}" 2>/dev/null || true
    rm -f "$VNC_SOCK" "$AUDIO_SOCK" /tmp/.X0-lock /tmp/.X11-unix/X0
}
trap cleanup EXIT INT TERM

echo "[velqi-apk-session] Starting Xtigervnc ${DISPLAY} (${GEOM}, AF_UNIX ${VNC_SOCK})..."
Xtigervnc "$DISPLAY" \
    -rfbunixpath "$VNC_SOCK" \
    -rfbunixmode 0600 \
    -SecurityTypes None \
    -nolisten tcp \
    -geometry "$GEOM" \
    -depth 24 \
    -AcceptSetDesktopSize=1 \
    -AlwaysShared=1 \
    -dpi 96 \
    -ac \
    >/run/velqi/xvnc.log 2>&1 &
XVNC_PID=$!

# Wait up to 8s for X11 & AF_UNIX socket
for _ in $(seq 1 80); do
    [ -S "$VNC_SOCK" ] && [ -S /tmp/.X11-unix/X0 ] && break
    kill -0 "$XVNC_PID" 2>/dev/null || { echo "[velqi-apk-session] ERROR: Xtigervnc exited early:"; cat /run/velqi/xvnc.log; exit 1; }
    sleep 0.1
done
[ -S "$VNC_SOCK" ] || { echo "[velqi-apk-session] ERROR: Timed out waiting for ${VNC_SOCK}"; exit 1; }

# Start PulseAudio streaming 48kHz stereo S16LE over AF_UNIX to Android AudioTrack bridge
if command -v pulseaudio >/dev/null 2>&1; then
    mkdir -p "${HOME}/.config/pulse"
    pulseaudio --kill >/dev/null 2>&1 || true
    pulseaudio --start --exit-idle-time=-1 --disable-shm=yes --disallow-exit \
        -n \
        -L "module-native-protocol-unix auth-anonymous=1" \
        -L "module-null-sink sink_name=velqi_out sink_properties=device.description=Android_Audio rate=48000 channels=2 format=s16le" \
        -L "module-simple-protocol-unix source=velqi_out.monitor socket=${AUDIO_SOCK} rate=48000 format=s16le channels=2 record=1 playback=0" \
        >/run/velqi/pulseaudio.log 2>&1 || true
    pactl set-default-sink velqi_out >/dev/null 2>&1 || true
fi

# Start D-Bus session if available
if command -v dbus-launch >/dev/null 2>&1; then
    eval "$(dbus-launch --sh-syntax)" || true
fi

# Start Openbox with Velqi configuration
mkdir -p "$HOME/.local/share/velqi"
date +%s > "$HOME/.local/share/velqi/session-start-ts"
export MOZ_GTK_TITLEBAR_DECORATION=system
export GTK_THEME=Velqi
if grep -qx 'dark=false' "$HOME/.config/velqi/theme.conf" 2>/dev/null; then
    export GTK_THEME=VelqiLight
fi
export FONTCONFIG_FILE=/etc/fonts/fonts.conf
if [ -f "$HOME/.config/velqi/input.conf" ]; then
    layout="$(sed -n 's/^keyboard_layout=//p' "$HOME/.config/velqi/input.conf" | head -1)"
    [ -z "$layout" ] || setxkbmap "$layout" || true
fi
OB_RC="/usr/share/velqi/openbox/rc.xml"
if [ "$GTK_THEME" = VelqiLight ] && [ -f "$OB_RC" ]; then
    sed 's@<name>Velqi</name>@<name>VelqiLight</name>@' "$OB_RC" > "$XDG_RUNTIME_DIR/velqi-light.xml"
    OB_RC="$XDG_RUNTIME_DIR/velqi-light.xml"
fi
if [ -f "$OB_RC" ]; then
    openbox --config-file "$OB_RC" >/run/velqi/openbox.log 2>&1 &
else
    openbox >/run/velqi/openbox.log 2>&1 &
fi
OB_PID=$!
sleep 0.3

# Launch Velqi Desktop Shell (shared C++/Qt5 shell)
echo "[velqi-apk-session] Starting velqi-shell..."
velqi-shell >/run/velqi/shell.log 2>&1 &
SHELL_PID=$!
if [ ! -f "$HOME/.config/velqi/welcome-complete" ]; then
    (sleep 0.6 && velqi-setup --android --force) >/run/velqi/welcome.log 2>&1 &
fi

# Keep session alive while Xtigervnc and velqi-shell run; restart velqi-shell automatically if it exits
while kill -0 "$XVNC_PID" 2>/dev/null; do
    if ! kill -0 "$SHELL_PID" 2>/dev/null; then
        echo "[velqi-apk-session] velqi-shell exited, restarting in 1s..."
        sleep 1
        kill -0 "$XVNC_PID" 2>/dev/null || break
        velqi-shell >/run/velqi/shell.log 2>&1 &
        SHELL_PID=$!
    fi
    sleep 1
done
EOSESSION
sudo chmod 755 "${SYSROOT_BASE}/usr/bin/velqi-apk-session"

# Remove qemu-aarch64-static before packaging for physical ARM64 Android devices
sudo rm -f "${SYSROOT_BASE}/usr/bin/qemu-aarch64-static" "${SYSROOT_BASE}/.velqi-runtime-ready"

echo "[runtime-arm64] Packaging ${RUNTIME_TAR}..."
sudo rm -f "$SYSROOT_BASE/etc/resolv.conf"
echo "# DNS supplied by Android" | sudo tee "$SYSROOT_BASE/etc/resolv.conf" >/dev/null
sudo tar --numeric-owner -czf "$RUNTIME_TAR" -C "$SYSROOT_BASE" .
sudo chown "$(id -u):$(id -g)" "$RUNTIME_TAR"
(cd "$OUT_DIR" && sha256sum "${RUNTIME_NAME}.tar.gz" > "${RUNTIME_NAME}.tar.gz.sha256")
SHA256="$(awk '{print $1}' "${RUNTIME_TAR}.sha256")"
SIZE_BYTES="$(stat -c%s "$RUNTIME_TAR")"
EXTRACTED_BYTES="$(sudo du -sb "$SYSROOT_BASE" | awk '{print $1}')"

# Restore marker for future fast incremental rebuilds
sudo cp "$(command -v qemu-aarch64-static)" "${SYSROOT_BASE}/usr/bin/qemu-aarch64-static"
sudo touch "${SYSROOT_BASE}/.velqi-runtime-ready"

cat > "${OUT_DIR}/velqi-android-apk-manifest.json" <<EOF
{
  "version": "${VELQI_VERSION}",
  "version_code": 205,
  "package_name": "dev.velqios.desktop.mobile",
  "arch": "arm64-v8a",
  "min_sdk": 29,
  "target_sdk": 36,
  "runtime": {
    "id": "${RUNTIME_NAME}",
    "version": "${VELQI_VERSION}",
    "filename": "${RUNTIME_NAME}.tar.gz",
    "url": "https://github.com/thsnek/velqios/releases/download/android-v${VELQI_VERSION}/${RUNTIME_NAME}.tar.gz",
    "sha256": "${SHA256}",
    "size_bytes": ${SIZE_BYTES},
    "extracted_bytes": ${EXTRACTED_BYTES}
  },
  "desktop_overlay": {
    "version": "${VELQI_VERSION}",
    "filename": "velqi-desktop-android-${VELQI_VERSION}-arm64.tar.gz",
    "url": "https://github.com/thsnek/velqios/releases/download/android-v${VELQI_VERSION}/velqi-desktop-android-${VELQI_VERSION}-arm64.tar.gz"
  },
  "apk": {
    "version": "${VELQI_VERSION}",
    "version_code": 205,
    "filename": "velqi-desktop-${VELQI_VERSION}-arm64.apk",
    "url": "https://github.com/thsnek/velqios/releases/download/android-v${VELQI_VERSION}/velqi-desktop-${VELQI_VERSION}-arm64.apk"
  },
  "built_at": "$(date -u +%Y-%m-%dT%H:%M:%SZ)",
  "release_notes": "Velqi Desktop 0.2.4 standalone Android APK (arm64-v8a): integrated PRoot, embedded X11 display engine, PulseAudio Android bridge, Material 3 setup and settings."
}
EOF

echo "================================================================"
echo "  Velqi Standalone APK ARM64 Runtime Build Complete!"
echo "  Runtime : ${RUNTIME_TAR} ($(du -h "$RUNTIME_TAR" | awk '{print $1}'))"
echo "  SHA256  : ${SHA256}"
echo "  Manifest: ${OUT_DIR}/velqi-android-apk-manifest.json"
echo "================================================================"
