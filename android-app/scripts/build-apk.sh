#!/usr/bin/env bash
# build-apk.sh — Reproducible builder for the standalone VelqiOS Desktop 0.2.3 ARM64 Android APK
# Outputs (when signing keystore is present):
#   out/velqi-desktop-0.2.3-arm64.apk (+ .sha256)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${APP_ROOT}/.." && pwd)"
OUT_DIR="${VELQI_OUT_DIR:-${REPO_ROOT}/out}"
VELQI_VERSION="0.2.3"
KEYSTORE_PATH="${VELQI_KEYSTORE_PATH:-}"
# Published build 203 signer; a signed build with any other certificate
# cannot update installed users in place and must never be released.
EXPECTED_CERT_SHA256="${VELQI_EXPECTED_CERT_SHA256:-4a73ac4146a24bef670129879909f4b67d9c80ba8e5b9ccde3a79ec738ddf7bf}"

export ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/opt/android-sdk}}"
export ANDROID_SDK_ROOT="$ANDROID_HOME"

mkdir -p "$OUT_DIR" 2>/dev/null || sudo mkdir -p "$OUT_DIR"
if [ ! -w "$OUT_DIR" ] && command -v sudo >/dev/null 2>&1; then
    sudo chown "$(id -u):$(id -g)" "$OUT_DIR"
fi

# 1. Ensure 16KB-page-aligned ARM64 PRoot native binaries exist
if [ ! -f "${APP_ROOT}/app/src/main/jniLibs/arm64-v8a/libproot.so" ] || \
   [ ! -f "${APP_ROOT}/app/src/main/jniLibs/arm64-v8a/libproot-loader.so" ]; then
    "${SCRIPT_DIR}/build-proot-ndk.sh"
fi

# 2. Write local.properties for Gradle
cat > "${APP_ROOT}/local.properties" <<EOF
sdk.dir=${ANDROID_HOME}
EOF

# 3. Run unit tests and assemble release ARM64 APK
echo "[build-apk] Running JVM unit tests and building release ARM64 APK..."
cd "$APP_ROOT"
GRADLE_BIN="${APP_ROOT}/gradlew"
[ -x "$GRADLE_BIN" ] || GRADLE_BIN="$(command -v gradle)"
"$GRADLE_BIN" --no-daemon testReleaseUnitTest assembleRelease

if [ -n "$KEYSTORE_PATH" ] && [ -n "${VELQI_KEYSTORE_PASS:-}" ] && [ -n "${VELQI_KEY_PASS:-}" ] && [ -f "$KEYSTORE_PATH" ] && [ -f "${APP_ROOT}/app/build/outputs/apk/release/app-release.apk" ]; then
    BUILT_APK="${APP_ROOT}/app/build/outputs/apk/release/app-release.apk"
    APK_OUT="${OUT_DIR}/velqi-desktop-${VELQI_VERSION}-arm64.apk"
    SIGNED=1
else
    BUILT_APK="${APP_ROOT}/app/build/outputs/apk/release/app-release-unsigned.apk"
    APK_OUT="${OUT_DIR}/velqi-desktop-${VELQI_VERSION}-arm64-unsigned.apk"
    SIGNED=0
fi
[ -f "$BUILT_APK" ] || { echo "ERROR: Built APK not found at $BUILT_APK" >&2; exit 1; }

cp -f "$BUILT_APK" "$APK_OUT"
(cd "$OUT_DIR" && sha256sum "$(basename "$APK_OUT")" > "$(basename "$APK_OUT").sha256")

APKSIGNER="${ANDROID_HOME}/build-tools/36.0.0/apksigner"
AAPT2="${ANDROID_HOME}/build-tools/36.0.0/aapt2"
if [ "$SIGNED" -eq 1 ]; then
    echo "[build-apk] Verifying APK signature..."
    CERTS="$("$APKSIGNER" verify --verbose --print-certs "$APK_OUT")"
    printf '%s\n' "$CERTS" | head -n 16
    ACTUAL_CERT_SHA256="$(printf '%s\n' "$CERTS" | sed -n 's/.*certificate SHA-256 digest: *//p' | head -n 1 | tr -d ': ' | tr 'A-F' 'a-f')"
    if [ "$ACTUAL_CERT_SHA256" != "$EXPECTED_CERT_SHA256" ]; then
        echo "ERROR: APK signer $ACTUAL_CERT_SHA256 does not match published VelqiOS Desktop Mobile signer $EXPECTED_CERT_SHA256; refusing to release a build that cannot update installed users." >&2
        exit 1
    fi
fi
echo "[build-apk] Verifying APK manifest metadata..."
"$AAPT2" dump badging "$APK_OUT" | grep -E "^(package:|sdkVersion:|targetSdkVersion:|application-label:|native-code:)"
echo "[build-apk] Verifying bundled ARM64 native libraries..."
unzip -l "$APK_OUT" | grep -E "lib/arm64-v8a/.*\.so$"

SHA256="$(awk '{print $1}' "${APK_OUT}.sha256")"
echo "================================================================"
echo "  VelqiOS Desktop ${VELQI_VERSION} Standalone ARM64 APK Ready!"
echo "  APK    : ${APK_OUT} ($(du -h "$APK_OUT" | awk '{print $1}'))"
echo "  SHA256 : ${SHA256}"
echo "================================================================"
