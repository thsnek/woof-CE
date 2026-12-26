# AGENTS.md — Velqi OS 0.2.0 Architecture & Development Guide

This repository contains **Velqi OS 0.2.0**, a lightweight, modern, bootable Linux desktop operating system built directly on Puppy Linux's **Woof-CE** foundation and **Debian 12 (Bookworm)**. Velqi OS ships a primary **64-bit `x86_64` / AMD64** modern PC edition and a **32-bit `x86` / `i686`** legacy & lightweight virtualization edition (including **Vectras VM on Android** and browser x86 emulation), producing reproducible hybrid **Legacy BIOS + UEFI** bootable **ISO** and persistent A/B **QCOW2** disk images.

---

## 1. Guiding Principles & Non-Negotiable Constraints

1. **Real Bootable OS**: Never simulate an OS. All builds produce real bootable Linux images (`vmlinuz` + `initrd.gz` + SquashFS rootfs + hybrid BIOS/UEFI GRUB2 bootloader) verifiable in `qemu-system-x86_64` (BIOS & OVMF UEFI) and `qemu-system-i386`.
2. **Single Repository**: All Woof-CE distro configurations, build scripts, C++/Qt5 desktop & application sources, native installer, first-time setup wizard, iconography, wallpapers, network/firewall/update tools, static GitHub Pages package index, and CI workflows live in this repository.
3. **Functional Modern OS First, Lightweight by Design**:
   - Ships a real, actively maintained default web browser (**Firefox ESR** from Debian Bookworm — zero Electron/Chromium bloat, full modern HTTPS/JS/tabs/bookmarks/downloads/private browsing).
   - Retains low idle RAM overhead (single resident Qt5 shell `velqi-shell`, ALSA audio, Openbox WM, adaptive ZRAM & performance profiles) while measuring desktop idle memory separately from active browser workloads.
   - Minimum tested RAM: `256 MB` (`x86`), `512 MB+` recommended for comfortable browsing.
4. **Native Tech Stack**:
   - **C++17 + Qt5 Widgets** (`libvelqi`) on **X11 (`Xorg`)** + **Openbox** (EWMH window snapping, workspaces, zero mandatory GPU/OpenGL compositor).
   - **No legacy Puppy wizards, ROX-Filer, JWM, fake toggles, fabricated hardware strings, or unverified architecture claims.**
5. **No Unapproved Merges**: Never merge branches into `testing` or `main` without explicit user permission.

---

## 2. Repository Layout

```text
.
├── AGENTS.md                             # Architectural guide (this file)
├── velqi/                                # All Velqi OS native C++/Qt5 & C source code
│   ├── CMakeLists.txt                    # Top-level CMake build (v0.2.0)
│   ├── assets/
│   │   ├── boot/velqi-splash.png         # Minimalist 1024x768 GRUB2 boot splash
│   │   ├── icons/                        # Minimalist Velqi V-mark, 14 flat-silhouette app icons, monochrome UI icons
│   │   └── wallpapers/                   # 6 optimized sculptural, architectural & atmospheric JPEG wallpapers
│   ├── bootsplash/                       # Early-boot /dev/fb0 framebuffer splash (C, V-mark + bitmap status + Esc logs)
│   ├── libs/velqi/                       # Shared UI & design system (libvelqi.so: Theme, Icon, Window snapping, PowerMenuDialog, ConfirmDialog, Performance)
│   ├── desktop/
│   │   ├── shell/                        # velqi-shell (wallpaper, top/bottom shelf, workspaces, launcher, quick settings, notifications)
│   │   ├── lock/                         # velqi-lock (lock/login screen with shadow/crypt auth + unified Power menu)
│   │   ├── notify/                       # velqi-notify (CLI client for notifications, power menu, desktop reload)
│   │   └── session/                      # velqi-session (restores display/input/power/locale/proxy, runs OOBE once), openbox-rc.xml, .desktop entries
│   ├── apps/
│   │   ├── files/                        # velqi-files (Files)
│   │   ├── settings/                     # velqi-settings (18 functional persisted categories + 20-field real About page)
│   │   ├── terminal/                     # velqi-terminal (Multi-tab POSIX PTY + ANSI)
│   │   ├── store/                        # velqi-store (Velqi Store — arch checks, deps, progress, repos, Debian/velqipkg)
│   │   ├── sysmon/                       # velqi-sysmon (System Monitor — /proc graphs & process mgmt)
│   │   ├── notes/                        # velqi-notes (Notes)
│   │   ├── gallery/                      # velqi-gallery (Gallery & wallpaper setter)
│   │   ├── calc/                         # velqi-calc (Calculator)
│   │   ├── clock/                        # velqi-clock (Clock, alarms, stopwatch, timer)
│   │   ├── archive/                      # velqi-archive (Archive Manager)
│   │   ├── updates/                      # velqi-updates (A/B Software Updates & Rollback)
│   │   ├── setup/                        # velqi-setup (9-step First-Time Setup OOBE wizard, offline-capable)
│   │   └── installer/                    # velqi-installer (Graphical disk installer: Guided GPT, Existing, Manual parted)
│   └── tools/
│       ├── velqi-pkg                     # Package manager CLI (.velqipkg + Debian repo + arch checks + deps)
│       ├── velqi-sysupdate               # Signed A/B slot updater & GRUB2/EXTLINUX rollback CLI
│       ├── velqi-netmgr                  # Native network manager (Wi-Fi/WPA, Ethernet DHCP/static, DNS, proxy, VPN, diagnostics)
│       ├── velqi-firewall                # Persistent iptables host firewall helper
│       ├── velqi-install-backend         # Explicit-confirmation disk partitioning, A/B copy & BIOS+UEFI GRUB2 installer backend
│       └── velqi-perf-apply              # Adaptive ZRAM (lzo-rle) & VM sysctl tuner
├── woof-distro/
│   ├── x86_64/debian/velqi/              # Primary 64-bit x86_64 / AMD64 modern PC edition (Debian Bookworm amd64)
│   ├── x86/debian/velqi/                 # 32-bit x86 / i686 legacy & VM edition (Debian Bookworm i386)
│   └── arm64/debian/velqi/README.md      # Honest ARM64 scaffolding & verification requirements (not yet built/supported)
├── woof-code/rootfs-petbuilds/
│   └── velqi-desktop/                    # Multi-arch Woof-CE petbuild compiling velqi/ inside target chroot
├── android/                              # Android / Termux:X11 ARM64 edition (installer, session launcher, audio, clipboard, OSK, userspace updater, catalog)
├── android-app/                          # Standalone Android APK (dev.velqios.desktop, API 29-36, arm64-v8a: NDK PRoot, C++17 X11/Audio JNI, Material 3 Setup & App Settings)
├── scripts/
│   ├── fetch-velqi-kernel.sh             # Multi-arch Woof-CE huge kernel fetcher (--arch x86_64|x86)
│   ├── build-velqi.sh                    # End-to-end hybrid BIOS+UEFI GRUB2 ISO + QCOW2 builder (--arch x86_64|x86)
│   ├── build-velqi-android-arm64.sh      # Reproducible ARM64 (aarch64) Android Desktop overlay tarball builder
│   ├── build-velqi-android-runtime.sh    # Reproducible Standalone APK Debian 12 + Xtigervnc + Velqi ARM64 runtime builder
│   ├── make-qcow2.sh                     # Builds hybrid BIOS+UEFI GPT persistent A/B QCOW2 image
│   ├── make-grub-splash.py               # Generates minimalist Velqi GRUB2 splash PNG
│   ├── run-qemu.sh                       # Convenience QEMU launcher (--arch x86_64|x86, --uefi, --virtio, --vectras)
│   └── sign-manifest.sh                  # Ed25519 signing/verification helper (OpenSSL)
└── docs/                                 # Static GitHub Pages catalog, browser edition notes, Android Termux:X11 & APK docs, release keys
```

---

## 3. CPU Architectures, Kernels & Memory

- **`x86_64` / AMD64 (Primary Modern PC Edition)**:
  - Uses official Woof-CE 64-bit usrmerge huge kernel (`6.18.71-x86_64`) with full multi-GB RAM addressing (no 853 MiB ceiling) and desktop hardware drivers preserved (Intel `i915`/`xe`, AMD `amdgpu`/`radeon`, NVIDIA `nouveau`, Wi-Fi/mac80211, Ethernet, Bluetooth, NVMe/SATA/VirtIO, ALSA/HDA audio, USB, ACPI battery/sensors, touchpads).
- **`x86` / `i686` (Legacy Hardware & Lightweight Virtualization Edition)**:
  - Uses official Woof-CE 32-bit usrmerge huge kernel (`6.18.71-x86`). Note that upstream Linux 6.18 removed `CONFIG_HIGHMEM64G`, limiting usable lowmem to ~853 MiB on this kernel (optimal for Vectras VM / v86 where 512–1024 MiB guest RAM + ZRAM is ideal). Users needing >1 GiB RAM on physical PCs should use **`velqi-0.2.1-x86_64`** or supply a 6.12 LTS `CONFIG_HIGHMEM64G=y` kernel via `VELQI_KERNEL_URL`.
- **`ARM64` / `AArch64` — Android Editions (Standalone APK & Termux:X11)**:
  - Both share the exact `velqi/` C++17/Qt5 desktop codebase (`VelqiPlatform` Android/StandaloneApk adaptation, live Touch/Mouse modes, responsive portrait/landscape shell, Android scoped storage, userspace updates).
  - **Standalone APK (`dev.velqios.desktop`, API 29–36, `arm64-v8a`)**: Bundles 16 KB-aligned `termux/proot` + loader in `nativeLibraryDir`, C++17 `ANativeWindow` embedded X11 display engine (`libvelqi_display.so`), PulseAudio `AudioTrack` bridge (`libvelqi_audio.so`), Material 3 8-screen setup, and 15-section native App Settings. Requires no external Termux or Termux:X11. See `docs/android/APK_INSTALL_AND_RECOVERY.md`.
  - **Termux:X11 Edition (`android/`)**: Native Termux:X11 + PulseAudio + PRoot/Native Termux mode. See `docs/android/ARCHITECTURE.md` and `docs/android/INSTALL.md`.
- **`ARM64` / `AArch64` — Bootable Linux ISO/QCOW2**:
  - Scaffolding documented in `woof-distro/arm64/debian/velqi/README.md`; not claimed as supported until built and boot-verified.

---

## 4. Hybrid BIOS + UEFI Boot & Persistent A/B Disk Layout

Both `scripts/make-qcow2.sh` and `velqi-installer` (`velqi-install-backend`) deploy a **hybrid GPT** layout bootable on both **Legacy BIOS** and **UEFI**:

| Partition | Size / FS | Label | Purpose |
| :--- | :--- | :--- | :--- |
| `p1` | `2 MiB` (`bios_grub`) | — | BIOS Boot Partition for `grub-install --target=i386-pc` on GPT |
| `p2` | `128 MiB` (`FAT32`, `esp`) | `VELQI_ESP` | UEFI System Partition (`EFI/BOOT/BOOTX64.EFI` and/or `BOOTIA32.EFI`) |
| `p3` | `1536 MiB` (`ext4`) | `VELQI_SYS` | Graphical GRUB2 config (`/boot/grub/grub.cfg`), A/B slots (`/slot_a`, `/slot_b`), `/boot/active_slot`, `/SAVESPEC` |
| `p4` | Remainder (`ext4`) | `VELQI_DATA` | Persistent user savefolder (`/velqisave`), Store apps (`/velqisave/opt/velqi/apps`), update staging (`/velqi-updates`) |

---

## 5. Building & Testing Locally

```bash
# Fast host C++/Qt5 desktop iteration + regression tests
cmake -S velqi -B build-velqi -G Ninja -DCMAKE_BUILD_TYPE=Release -DVELQI_TESTS=ON
cmake --build build-velqi
ctest --test-dir build-velqi --output-on-failure

# Android / Termux:X11 ARM64 (aarch64) Desktop bundle & Standalone APK runtime
./scripts/build-velqi-android-arm64.sh
./scripts/build-velqi-android-runtime.sh

# Standalone ARM64 Android APK (dev.velqios.desktop, API 29-36)
./android-app/scripts/build-apk.sh

# Full reproducible Hybrid BIOS+UEFI ISO & Persistent QCOW2 builds (PC editions)
./scripts/build-velqi.sh --arch x86_64   # Primary modern 64-bit edition
./scripts/build-velqi.sh --arch x86      # Legacy 32-bit / Vectras / Browser edition

# Boot in QEMU (Legacy BIOS or OVMF UEFI)
./scripts/run-qemu.sh --arch x86_64 --iso out/velqi-0.2.1-x86_64.iso --ram 2048 --cpus 2
./scripts/run-qemu.sh --arch x86_64 --iso out/velqi-0.2.1-x86_64.iso --ram 2048 --cpus 2 --uefi
./scripts/run-qemu.sh --arch x86_64 --qcow2 out/velqi-0.2.1-x86_64.qcow2 --ram 2048 --cpus 2 --uefi --virtio
./scripts/run-qemu.sh --arch x86 --qcow2 out/velqi-0.2.1-x86.qcow2 --vectras
```
