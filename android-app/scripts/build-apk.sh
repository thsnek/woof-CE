#!/usr/bin/env bash
# build-apk.sh — Reproducible builder for the standalone Velqi Desktop 0.2.1 ARM64 Android APK
# Outputs:
#   out/velqi-desktop-0.2.1-arm64.apk (+ .sha256)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${APP_ROOT}/.." && pwd)"
OUT_DIR="${VELQI_OUT_DIR:-${REPO_ROOT}/out}"
VELQI_VERSION="0.2.1"
APK_OUT="${OUT_DIR}/velqi-desktop-${VELQI_VERSION}-arm64.apk"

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

# 2. Generate a local signing keystore if VELQI_KEYSTORE_PATH is not provided
KEYSTORE_PATH="${VELQI_KEYSTORE_PATH:-${APP_ROOT}/velqi-signing.jks}"
if [ ! -f "$KEYSTORE_PATH" ]; then
    echo "[build-apk] Generating local APK signing keystore at ${KEYSTORE_PATH}..."
    keytool -genkeypair -v \
        -keystore "$KEYSTORE_PATH" \
        -storepass "${VELQI_KEYSTORE_PASS:-velqi-dev-store}" \
        -alias "${VELQI_KEY_ALIAS:-velqi}" \
        -keypass "${VELQI_KEY_PASS:-velqi-dev-store}" \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Velqi OS, OU=Android Desktop, O=Velqi, L=Bucharest, C=RO"
fi

# 3. Write local.properties for Gradle
cat > "${APP_ROOT}/local.properties" <<EOF
sdk.dir=${ANDROID_HOME}
EOF

# 4. Run unit tests and assemble signed release ARM64 APK
echo "[build-apk] Running JVM unit tests and building release ARM64 APK..."
cd "$APP_ROOT"
GRADLE_BIN="${APP_ROOT}/gradlew"
[ -x "$GRADLE_BIN" ] || GRADLE_BIN="$(command -v gradle)"
"$GRADLE_BIN" --no-daemon testReleaseUnitTest assembleRelease

BUILT_APK="${APP_ROOT}/app/build/outputs/apk/release/app-release.apk"
[ -f "$BUILT_APK" ] || { echo "ERROR: Built APK not found at $BUILT_APK" >&2; exit 1; }

cp -f "$BUILT_APK" "$APK_OUT"
(cd "$OUT_DIR" && sha256sum "$(basename "$APK_OUT")" > "$(basename "$APK_OUT").sha256")

# 5. Verify APK signature, package metadata, and bundled ARM64 native libraries
APKSIGNER="${ANDROID_HOME}/build-tools/36.0.0/apksigner"
AAPT2="${ANDROID_HOME}/build-tools/36.0.0/aapt2"
echo "[build-apk] Verifying APK signature..."
"$APKSIGNER" verify --verbose "$APK_OUT" | head -n 15
echo "[build-apk] Verifying APK manifest metadata..."
"$AAPT2" dump badging "$APK_OUT" | grep -E "^(package:|sdkVersion:|targetSdkVersion:|application-label:|native-code:)"
echo "[build-apk] Verifying bundled ARM64 native libraries..."
unzip -l "$APK_OUT" | grep -E "lib/arm64-v8a/.*\.so$"

SHA256="$(awk '{print $1}' "${APK_OUT}.sha256")"
echo "================================================================"
echo "  Velqi Desktop ${VELQI_VERSION} Standalone ARM64 APK Ready!"
echo "  APK    : ${APK_OUT} ($(du -h "$APK_OUT" | awk '{print $1}'))"
echo "  SHA256 : ${SHA256}"
echo "================================================================"
