#!/usr/bin/env bash
# build-proot-ndk.sh — Builds 16KB-page-aligned ARM64 termux/proot + loader for Android 10–16 (API 29–36)
# Output:
#   android-app/app/src/main/jniLibs/arm64-v8a/libproot.so
#   android-app/app/src/main/jniLibs/arm64-v8a/libproot-loader.so
#
# Licensing: PRoot is GPL-2.0-or-later; talloc is LGPL-3.0-or-later.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
OUT_DIR="${APP_ROOT}/app/src/main/jniLibs/arm64-v8a"
WORK_DIR="${VELQI_PROOT_WORK:-/tmp/velqi-proot-ndk-build}"

PROOT_VER="5.1.107.105"
PROOT_URL="https://github.com/termux/proot/archive/refs/tags/v${PROOT_VER}.tar.gz"
TALLOC_VER="2.4.2"
TALLOC_URL="https://www.samba.org/ftp/talloc/talloc-${TALLOC_VER}.tar.gz"

# Locate Android NDK
NDK_DIR="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
if [ -z "$NDK_DIR" ]; then
    SDK_DIR="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/opt/android-sdk}}"
    if [ -d "${SDK_DIR}/ndk" ]; then
        NDK_DIR="$(ls -d "${SDK_DIR}"/ndk/* 2>/dev/null | sort -V | tail -n 1 || true)"
    fi
fi
[ -n "$NDK_DIR" ] && [ -d "$NDK_DIR" ] || { echo "ERROR: Android NDK not found. Set ANDROID_NDK_HOME." >&2; exit 1; }

TOOLCHAIN="${NDK_DIR}/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="${TOOLCHAIN}/aarch64-linux-android29-clang"
AR="${TOOLCHAIN}/llvm-ar"
RANLIB="${TOOLCHAIN}/llvm-ranlib"
STRIP="${TOOLCHAIN}/llvm-strip"
OBJCOPY="${TOOLCHAIN}/llvm-objcopy"
OBJDUMP="${TOOLCHAIN}/llvm-objdump"
READELF="${TOOLCHAIN}/llvm-readelf"

[ -x "$CC" ] || { echo "ERROR: NDK compiler not found at $CC" >&2; exit 1; }

mkdir -p "$WORK_DIR" "$OUT_DIR"

# 1. Fetch sources (cached in WORK_DIR)
if [ ! -d "${WORK_DIR}/talloc-${TALLOC_VER}" ]; then
    echo "[proot-ndk] Downloading talloc ${TALLOC_VER}..."
    curl -fsSL "$TALLOC_URL" | tar -xz -C "$WORK_DIR"
fi
if [ ! -d "${WORK_DIR}/proot-${PROOT_VER}" ]; then
    echo "[proot-ndk] Downloading termux/proot v${PROOT_VER}..."
    curl -fsSL "$PROOT_URL" | tar -xz -C "$WORK_DIR"
fi

# 2. Build static libtalloc.a directly for aarch64-linux-android29 (no waf/host-python cross issues)
TALLOC_SRC="${WORK_DIR}/talloc-${TALLOC_VER}"
TALLOC_BLD="${WORK_DIR}/build-talloc"
rm -rf "$TALLOC_BLD" && mkdir -p "$TALLOC_BLD/include"
cp "${TALLOC_SRC}/talloc.h" "$TALLOC_BLD/include/"

cat > "${TALLOC_BLD}/config.h" <<'EOF'
#pragma once
#define TALLOC_BUILD_VERSION_MAJOR 2
#define TALLOC_BUILD_VERSION_MINOR 4
#define TALLOC_BUILD_VERSION_RELEASE 2
#define HAVE_SYS_AUXV_H 1
#define HAVE_GETAUXVAL 1
#define HAVE_STRNLEN 1
#define HAVE_STRDUP 1
#define HAVE_STRNDUP 1
#define HAVE_VASPRINTF 1
#define HAVE_ASPRINTF 1
#define HAVE_SNPRINTF 1
#define HAVE_VSNPRINTF 1
#define HAVE_VA_COPY 1
#define HAVE_BOOL 1
#define HAVE_STDBOOL_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDDEF_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_STRINGS_H 1
#define HAVE_UNISTD_H 1
#define HAVE_ERRNO_H 1
#define HAVE_LIMITS_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_CONSTRUCTOR_ATTRIBUTE 1
#define HAVE_DESTRUCTOR_ATTRIBUTE 1
#define HAVE_VISIBILITY_ATTR 1
#define HAVE_DECL_STRNLEN 1
#define SIZEOF_SIZE_T 8
#define SIZEOF_VOID_P 8
#define _PUBLIC_ __attribute__((visibility("default")))
#define _PRIVATE_ __attribute__((visibility("hidden")))
#define talloc_strndup_append_buffer talloc_strndup_append_buffer
EOF

cat > "${TALLOC_BLD}/replace.h" <<'EOF'
#pragma once
#include "config.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <unistd.h>
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif
#ifndef PRINTF_ATTRIBUTE
#define PRINTF_ATTRIBUTE(a,b) __attribute__((format(printf, a, b)))
#endif
#ifndef UNUSED
#define UNUSED(param) param __attribute__((unused))
#endif
#ifndef likely
#define likely(x) __builtin_expect(!!(x), 1)
#endif
#ifndef unlikely
#define unlikely(x) __builtin_expect(!!(x), 0)
#endif
#ifndef ZERO_STRUCT
#define ZERO_STRUCT(x) memset((char *)&(x), 0, sizeof(x))
#endif
EOF

echo "[proot-ndk] Compiling static libtalloc.a (arm64-v8a)..."
"$CC" -O2 -fPIC -I"${TALLOC_BLD}" -I"${TALLOC_SRC}" \
    -DHAVE_CONFIG_H -c "${TALLOC_SRC}/talloc.c" -o "${TALLOC_BLD}/talloc.o"
"$AR" rcs "${TALLOC_BLD}/libtalloc.a" "${TALLOC_BLD}/talloc.o"
"$RANLIB" "${TALLOC_BLD}/libtalloc.a"

# 3. Build termux/proot + unbundled loader for arm64-v8a (16KB page aligned for Android 15/16)
PROOT_SRC="${WORK_DIR}/proot-${PROOT_VER}/src"
PROOT_BLD="${WORK_DIR}/build-proot"
rm -rf "$PROOT_BLD" && mkdir -p "$PROOT_BLD"
cp -a "${PROOT_SRC}/." "${PROOT_BLD}/"
sed -i '1i #include <string.h>' "${PROOT_BLD}/extension/ashmem_memfd/ashmem_memfd.c"

echo "[proot-ndk] Compiling termux/proot v${PROOT_VER} + loader (arm64-v8a, 16KB aligned)..."
make -C "$PROOT_BLD" -f GNUmakefile -j"$(nproc)" \
    V=0 \
    CC="$CC" \
    STRIP="$STRIP" \
    OBJCOPY="$OBJCOPY" \
    OBJDUMP="$OBJDUMP" \
    PROOT_UNBUNDLE_LOADER="/usr/libexec/proot" \
    CPPFLAGS="-D_FILE_OFFSET_BITS=64 -D_GNU_SOURCE -D__ANDROID__ -I. -I${TALLOC_BLD}/include" \
    CFLAGS="-O2 -fPIE -DPROOT_UNBUNDLE_LOADER=\\\"/usr/libexec/proot\\\" -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-deprecated-declarations" \
    LDFLAGS="-pie -L${TALLOC_BLD} -Wl,-Bstatic -ltalloc -Wl,-Bdynamic -Wl,-z,noexecstack -Wl,-z,max-page-size=16384" \
    LOADER_LDFLAGS="-static -nostdlib -Wl,--build-id=none,-Ttext=0x2000000000,--rosegment,-z,noexecstack,-z,max-page-size=16384" \
    loader/loader proot

cp -f "${PROOT_BLD}/proot" "${OUT_DIR}/libproot.so"
cp -f "${PROOT_BLD}/loader/loader" "${OUT_DIR}/libproot-loader.so"
"$STRIP" --strip-unneeded "${OUT_DIR}/libproot.so" "${OUT_DIR}/libproot-loader.so" 2>/dev/null || true
chmod 755 "${OUT_DIR}/libproot.so" "${OUT_DIR}/libproot-loader.so"

echo "[proot-ndk] Verifying ARM64 ELF & 16KB alignment..."
for f in "${OUT_DIR}/libproot.so" "${OUT_DIR}/libproot-loader.so"; do
    desc="$(file -b "$f")"
    echo "  $(basename "$f"): $desc ($(du -h "$f" | awk '{print $1}'))"
    echo "$desc" | grep -qiE "ARM aarch64|aarch64" || { echo "ERROR: Not ARM64 ELF: $f" >&2; exit 1; }
    "$READELF" -l "$f" | grep -E "LOAD" | head -n 4
done

echo "[proot-ndk] Done -> ${OUT_DIR}"
