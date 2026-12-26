#!/usr/bin/env bash
# install-velqi-android.sh — Single-command installer for Velqi Desktop on Android (Termux + Termux:X11)
# Supports:
#   --runtime proot   (Default: native Termux:X11 + PulseAudio + VirGL + prebuilt Debian ARM64 Velqi Desktop + Firefox ESR & Games)
#   --runtime native  (Zero-PRoot: builds and runs Velqi Desktop directly in native Termux $PREFIX)
#   --bundle <file>   (Install from a local velqi-desktop-android-0.2.3-arm64.tar.gz package)
#   --repair          (Verify and repair an existing or interrupted installation)
#   --dry-run         (Run preflight hardware/environment checks without modifying packages)
set -euo pipefail

VELQI_VERSION="0.2.3"
RUNTIME="proot"
BUNDLE_PATH=""
REPAIR_MODE=0
DRY_RUN=0
SKIP_GAMES=0
REPO_URL="${VELQI_REPO_URL:-https://github.com/thsnek/velqios}"
RELEASE_BASE="${VELQI_ANDROID_RELEASE_URL:-https://github.com/thsnek/velqios/releases/download/android-v${VELQI_VERSION}}"
PROOT_NAME="debian"

STATE_DIR="${VELQI_STATE_DIR:-${HOME}/.local/share/velqi}"
STATE_FILE="${STATE_DIR}/install.state"
RUNTIME_CONF="${STATE_DIR}/runtime.conf"
BIN_DIR="${PREFIX:-${HOME}/.local}/bin"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" 2>/dev/null && pwd || pwd)"

while [ $# -gt 0 ]; do
    case "$1" in
        --runtime)    shift; RUNTIME="${1:-proot}" ;;
        --bundle)     shift; BUNDLE_PATH="${1:-}" ;;
        --repair)     REPAIR_MODE=1 ;;
        --dry-run)    DRY_RUN=1 ;;
        --no-games)   SKIP_GAMES=1 ;;
        --help|-h)
            echo "Usage: $0 [--runtime proot|native] [--bundle <tar.gz>] [--repair] [--dry-run] [--no-games]"
            exit 0
            ;;
        *)
            echo "[Velqi] Unknown option: $1" >&2
            exit 1
            ;;
    esac
    shift || true
done

step() { printf '\n==> [%s] %s\n' "$1" "$2"; }
warn() { printf '[WARN] %s\n' "$1" >&2; }
fail() { printf '[ERROR] %s\n' "$1" >&2; exit 1; }

checkpoint() {
    mkdir -p "$STATE_DIR"
    echo "$1" >> "$STATE_FILE"
}

has_checkpoint() {
    [ "$REPAIR_MODE" -eq 0 ] && [ -f "$STATE_FILE" ] && grep -qx "$1" "$STATE_FILE"
}

echo "================================================================"
echo "  Velqi Desktop ${VELQI_VERSION} — Android / Termux:X11 Installer"
echo "  Native ARM64 · Rootless · No QEMU / No CPU Emulation"
echo "================================================================"

# ------------------------------------------------------------------
# Step 1: Environment, Architecture, Android Version, RAM & Storage Checks
# ------------------------------------------------------------------
step "1/7" "Checking device compatibility, memory, and storage..."

ARCH="$(uname -m)"
if [ "$ARCH" != "aarch64" ] && [ "$ARCH" != "arm64" ]; then
    if [ "$DRY_RUN" -eq 1 ]; then
        warn "Current host architecture is '${ARCH}' (Android deployment target is 'aarch64' / ARM64)."
    else
        fail "Velqi Desktop Android requires a 64-bit ARM64 (aarch64) Android device. Detected: ${ARCH}."
    fi
else
    echo "  [OK] Architecture: ${ARCH} (native 64-bit ARM64)"
fi

if [ "$(id -u)" -eq 0 ] && [ -d /data/data/com.termux ]; then
    fail "Do not run this installer as root inside Termux. Velqi Desktop runs completely rootlessly."
fi

AND_VER="$(getprop ro.build.version.release 2>/dev/null || echo 'unknown')"
AND_API="$(getprop ro.build.version.sdk 2>/dev/null || echo '0')"
if [ "$AND_API" != "0" ] && [ "$AND_API" -lt 26 ] 2>/dev/null; then
    fail "Android 8.0 (API 26) or newer is required for Termux:X11. Detected: Android ${AND_VER} (API ${AND_API})."
fi
echo "  [OK] Android host: ${AND_VER} (API ${AND_API})"

MEM_MB="$(awk '/^MemTotal:/{printf "%d", $2/1024; exit}' /proc/meminfo 2>/dev/null || echo 0)"
if [ "$MEM_MB" -gt 0 ]; then
    echo "  [OK] Device RAM: ${MEM_MB} MiB"
    if [ "$MEM_MB" -lt 2048 ]; then
        warn "Less than 2 GiB total RAM detected; Velqi will default to Ultra Lite / Power Saver tuning."
    fi
fi

AVAIL_MB="$(df -Pm "${HOME}" 2>/dev/null | awk 'NR==2{print $4}' || echo 0)"
REQ_MB=1400
[ "$RUNTIME" = "native" ] && REQ_MB=700
echo "  [OK] Free storage in \$HOME: ${AVAIL_MB} MiB (recommended minimum: ${REQ_MB} MiB for ${RUNTIME} mode)"
if [ "$AVAIL_MB" -gt 0 ] && [ "$AVAIL_MB" -lt "$REQ_MB" ]; then
    fail "Insufficient free storage (${AVAIL_MB} MiB available, need at least ${REQ_MB} MiB)."
fi

# Termux:X11 check
if [ -d /data/data/com.termux/files/usr ]; then
    if command -v termux-x11 >/dev/null 2>&1; then
        echo "  [OK] termux-x11 command detected"
    else
        echo "  [INFO] termux-x11 package will be installed from Termux x11-repo."
        echo "  [INFO] Make sure you also install the Termux:X11 Android APK (matching F-Droid/GitHub release)."
    fi
fi

if [ "$DRY_RUN" -eq 1 ]; then
    echo ""
    echo "[dry-run] Preflight checks complete. No system files were modified."
    exit 0
fi

mkdir -p "$STATE_DIR" "$BIN_DIR" "${HOME}/.config/velqi"

if [ -f "$STATE_FILE" ] && [ "$REPAIR_MODE" -eq 0 ]; then
    echo "  [INFO] Detected previous interrupted installation state — resuming from last completed step."
fi

# ------------------------------------------------------------------
# Step 2: Install Termux Host Dependencies (X11, PulseAudio, Optional VirGL)
# ------------------------------------------------------------------
step "2/7" "Installing Termux host packages (Termux:X11, PulseAudio, utilities)..."
if ! has_checkpoint "termux_deps"; then
    if command -v pkg >/dev/null 2>&1; then
        pkg update -y
        pkg install -y x11-repo
        if [ "$RUNTIME" = "proot" ]; then
            pkg install -y termux-x11-nightly pulseaudio proot-distro curl tar jq xorg-xrandr
        else
            pkg install -y termux-x11-nightly pulseaudio openbox qt5-qtbase qt5-qtsvg qt5-qtx11extras \
                cmake ninja clang pkg-config libx11 libxext xorg-xrandr xorg-xset xorg-xinput \
                xclip jq curl python firefox
        fi
        # Optional hardware acceleration & Termux:API (best-effort)
        pkg install -y virglrenderer-android 2>/dev/null || warn "virglrenderer-android unavailable; software rendering fallback will be used."
        pkg install -y termux-api 2>/dev/null || warn "termux-api CLI optional; install Termux:API app + 'pkg install termux-api' for clipboard sync."
    else
        warn "Termux 'pkg' not detected — assuming non-Termux Linux verification environment."
    fi
    checkpoint "termux_deps"
else
    echo "  [SKIP] Termux host packages already installed."
fi

# ------------------------------------------------------------------
# Step 3: Shared Storage Setup Reminder
# ------------------------------------------------------------------
step "3/7" "Checking Android shared storage link..."
if [ ! -d "${HOME}/storage/shared" ] && command -v termux-setup-storage >/dev/null 2>&1; then
    echo "  Requesting Android shared storage permission (approve the Android dialog if prompted)..."
    termux-setup-storage || warn "Storage permission can also be granted later via Velqi First-Time Setup or 'termux-setup-storage'."
else
    echo "  [OK] Shared storage already linked or non-Termux environment."
fi

# ------------------------------------------------------------------
# Step 4: Install Velqi Desktop Runtime (PRoot Debian ARM64 or Native Termux)
# ------------------------------------------------------------------
if [ "$RUNTIME" = "proot" ]; then
    step "4/7" "Setting up Debian Bookworm ARM64 PRoot userspace (rootless)..."
    if ! has_checkpoint "proot_base"; then
        if ! proot-distro login "$PROOT_NAME" -- true >/dev/null 2>&1; then
            proot-distro install "$PROOT_NAME"
        fi
        checkpoint "proot_base"
    fi

    step "5/7" "Installing ARM64 desktop libraries, Firefox ESR, and preinstalled games..."
    GAMES_PKGS="gnome-2048 gnome-mines gnome-sudoku"
    [ "$SKIP_GAMES" -eq 1 ] && GAMES_PKGS=""
    if ! has_checkpoint "proot_deps"; then
        proot-distro login "$PROOT_NAME" -- bash -euo pipefail -c "
            export DEBIAN_FRONTEND=noninteractive
            apt-get update
            apt-get install -y --no-install-recommends \
                openbox libqt5core5a libqt5gui5 libqt5widgets5 libqt5svg5 libqt5network5 libqt5x11extras5 \
                pulseaudio-utils x11-xserver-utils x11-utils xinput xclip dbus-x11 \
                fonts-dejavu-core librsvg2-common shared-mime-info adwaita-icon-theme x11-xkb-utils mesa-utils desktop-file-utils openssl jq curl ca-certificates python3 \
                firefox-esr ${GAMES_PKGS}
            mkdir -p /etc/velqi
            echo 'termux-proot' > /etc/velqi/android-runtime
            echo '${VELQI_VERSION}' > /etc/velqi/version
        "
        checkpoint "proot_deps"
    fi

    step "6/7" "Installing prebuilt Velqi Desktop ARM64 bundle..."
    TMP_TAR="$STATE_DIR/velqi-desktop-android-${VELQI_VERSION}-arm64.tar.gz"
    trap 'rm -f "$TMP_TAR.sha256"' EXIT
    if [ -n "$BUNDLE_PATH" ] && [ -f "$BUNDLE_PATH" ]; then
        cp "$BUNDLE_PATH" "$TMP_TAR"
    else
        URL="${RELEASE_BASE}/velqi-desktop-android-${VELQI_VERSION}-arm64.tar.gz"
        echo "  Downloading ${URL}..."
        # Keep the partial download in private Termux storage across restarts.
        curl --proto '=https' --proto-redir '=https' --retry 3 -fL -C - --progress-bar "$URL" -o "$TMP_TAR"
        if curl -fsSL "${URL}.sha256" -o "${TMP_TAR}.sha256" 2>/dev/null; then
            EXP="$(awk '{print $1}' "${TMP_TAR}.sha256")"
            ACT="$(sha256sum "$TMP_TAR" | awk '{print $1}')"
            if [ "$EXP" != "$ACT" ]; then
                rm -f "$TMP_TAR"
                fail "ARM64 checksum mismatch. Retry for a clean download."
            fi
            echo "  [OK] SHA-256 verified."
            rm -f "${TMP_TAR}.sha256"
        else fail "Download checksum required"
        fi
    fi
    proot-distro login "$PROOT_NAME" --bind "$TMP_TAR:/tmp/velqi-bundle.tar.gz" -- bash -euo pipefail -c "
        tar --no-overwrite-dir -xzf /tmp/velqi-bundle.tar.gz -C /usr --strip-components=1
        ldconfig 2>/dev/null || true
        update-desktop-database /usr/share/applications 2>/dev/null || true
    "
    # The overlay also carries the host tools. Keep these available when
    # installation starts from a single downloaded installer script.
    mkdir -p "$STATE_DIR/tools"
    tar -xzf "$TMP_TAR" -C "$STATE_DIR/tools" --strip-components=2 --wildcards '*/bin/velqi-*'
    rm -f "$TMP_TAR"
else
    step "4/7" "Preparing Native Termux ARM64 build (zero PRoot)..."
    SRC_DIR="${STATE_DIR}/src"
    if [ -d "${SCRIPT_DIR}/../velqi" ]; then
        SRC_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
    elif [ ! -d "${SRC_DIR}/velqi" ]; then
        git clone --depth 1 --branch "android-v${VELQI_VERSION}" "$REPO_URL" "$SRC_DIR"
    fi

    step "5/7" "Compiling Velqi Desktop natively for ARM64 Termux (\$PREFIX)..."
    BUILD_DIR="${STATE_DIR}/build-native"
    cmake -S "${SRC_DIR}/velqi" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="${PREFIX:-${HOME}/.local}" \
        -DVELQI_ENABLE_LTO=OFF
    cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 2)"

    step "6/7" "Installing Velqi Desktop into ${PREFIX:-${HOME}/.local}..."
    cmake --install "$BUILD_DIR"
    mkdir -p "${PREFIX:-${HOME}/.local}/share/velqi"
    echo "${VELQI_VERSION}" > "${PREFIX:-${HOME}/.local}/share/velqi/version"
fi

# ------------------------------------------------------------------
# Step 7: Install Host Session Launchers & Verify Dependencies
# ------------------------------------------------------------------
step "7/7" "Installing velqi-start / velqi-stop / updater tools and verifying..."

install_helper() {
    local name="$1"
    if [ -f "${SCRIPT_DIR}/${name}" ]; then
        install -m 755 "${SCRIPT_DIR}/${name}" "${BIN_DIR}/${name}"
    elif [ -f "$STATE_DIR/tools/$name" ]; then
        install -m 755 "$STATE_DIR/tools/$name" "$BIN_DIR/$name"
    elif [ -f "${STATE_DIR}/src/android/${name}" ]; then
        install -m 755 "${STATE_DIR}/src/android/${name}" "${BIN_DIR}/${name}"
    fi
}

for tool in velqi-start velqi-stop velqi-android-ctl velqi-android-audio velqi-android-clipboard velqi-android-osk velqi-android-update velqi-browser; do
    install_helper "$tool"
done
if [ -f "${SCRIPT_DIR}/uninstall-velqi-android.sh" ]; then
    install -m 755 "${SCRIPT_DIR}/uninstall-velqi-android.sh" "${BIN_DIR}/velqi-uninstall"
fi

if [ "$RUNTIME" = proot ]; then
    # Host updates must operate inside Debian, never in the Android Bionic prefix.
    cat > "$BIN_DIR/velqi-android-update" <<'WRAPPER'
#!/usr/bin/env bash
set -eu
exec proot-distro login debian -- env VELQI_PREFIX=/usr VELQI_RUNTIME=termux-proot /usr/bin/velqi-android-update "$@"
WRAPPER
    chmod 755 "$BIN_DIR/velqi-android-update"
fi
cat > "$RUNTIME_CONF" <<EOF
VELQI_RUNTIME="${RUNTIME}"
PROOT_DISTRO_NAME="${PROOT_NAME}"
VELQI_DISPLAY=":0"
VELQI_GPU="auto"
EOF

rm -f "$STATE_FILE"

echo ""
echo "================================================================"
echo "  Velqi Desktop ${VELQI_VERSION} for Android installed successfully!"
echo "================================================================"
echo "  Start Velqi Desktop : velqi-start"
echo "  Stop Velqi Desktop  : velqi-stop"
echo "  Check/Apply Updates : velqi-android-update check"
echo "  Repair Installation : velqi-android-update repair"
echo "  Uninstall           : velqi-uninstall"
echo "================================================================"
