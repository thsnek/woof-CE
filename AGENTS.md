# AGENTS.md — Velqi OS Architecture & Development Guide

This repository contains **Velqi OS**, a lightweight, modern, bootable Linux operating system built directly on Puppy Linux's **Woof-CE** foundation. Velqi OS targets **32-bit x86 (`i386` / `i686` non-PAE)** QEMU virtual machines (including **Vectras VM on Android**) and produces reproducible bootable **ISO** and persistent **QCOW2** disk images.

---

## 1. Guiding Principles & Non-Negotiable Constraints

1. **Real Bootable OS**: Never simulate an OS. All builds produce real bootable Linux images (`vmlinuz` + `initrd.gz` + SquashFS rootfs + bootloader) verifiable in `qemu-system-i386`.
2. **Single Repository**: All Woof-CE distro configuration, build scripts, C++/Qt5 desktop & application sources, iconography, wallpapers, update tools, static GitHub Pages package index, and CI workflows live in this repository.
3. **Optimization Targets**:
   - ISO size target: `< 200 MB` (achieved via stripped Bookworm i386 package list, trimmed QEMU/VM kernel `zdrv`, progressive compressed wallpapers, and XZ BCJ x86 SquashFS compression).
   - Idle RAM target: `< 128 MB` (single resident Qt5 shell process `velqi-shell`, ALSA audio without heavy daemon overhead, minimal Openbox WM, zero Electron/Chromium/webviews).
   - Minimum RAM target: `256 MB` (`qemu-system-i386 -m 256`).
4. **Native, Lightweight Tech Stack**:
   - **C++17 + Qt5 Widgets** (`libqt5core5a`, `libqt5gui5`, `libqt5widgets5`, `libqt5svg5`, `libqt5network5`, `libqt5x11extras5`) on **X11 (`Xorg`)** + **Openbox** (EWMH window management, zero mandatory GPU acceleration or OpenGL compositor).
   - **No Electron, Chromium, webviews, GTK2/GTK3 desktop bloat, ROX-Filer, JWM, or legacy Puppy wizards/branding.**
5. **No Unapproved Merges**: Never merge branches into `testing` or `main` without explicit user permission.

---

## 2. Repository Layout

```text
.
├── AGENTS.md                             # Architectural guide (this file)
├── velqi/                                # All Velqi OS native C++/Qt5 & C source code
│   ├── CMakeLists.txt                    # Top-level CMake build for all Velqi OS components
│   ├── assets/
│   │   ├── icons/                        # Minimalist Velqi mark, 11 flat-silhouette app icons, Material Symbols UI icons
│   │   └── wallpapers/                   # 6 optimized sculptural, architectural & atmospheric JPEG wallpapers
│   ├── bootsplash/                       # Early-boot /dev/fb0 framebuffer splash (pure C, geometric Velqi mark)
│   ├── libs/
│   │   └── velqi/                        # Shared UI & design system library (libvelqi.so)
│   ├── desktop/
│   │   ├── shell/                        # velqi-shell (wallpaper, shelf, launcher, quick settings, notifications)
│   │   ├── lock/                         # velqi-lock (lock screen & login screen with shadow/crypt auth)
│   │   ├── notify/                       # velqi-notify (CLI client for IPC notifications & shell toggles)
│   │   └── session/                      # velqi-session, Openbox rc.xml, .desktop entries
│   ├── apps/
│   │   ├── files/                        # velqi-files (Files)
│   │   ├── settings/                     # velqi-settings (Settings)
│   │   ├── terminal/                     # velqi-terminal (Terminal — multi-tab POSIX PTY + ANSI)
│   │   ├── store/                        # velqi-store (Velqi Store — static repo + .velqipkg)
│   │   ├── sysmon/                       # velqi-sysmon (System Monitor — /proc graphs & process mgmt)
│   │   ├── notes/                        # velqi-notes (Notes — persistent editorial note studio)
│   │   ├── gallery/                      # velqi-gallery (Gallery — photo browser/viewer & wallpaper setter)
│   │   ├── calc/                         # velqi-calc (Calculator — expression parser + scientific)
│   │   ├── clock/                        # velqi-clock (Clock — precision analog/digital, alarms, stopwatch, timer)
│   │   ├── archive/                      # velqi-archive (Archive Manager — tar/gz/xz/bz2/zst/zip/7z)
│   │   └── updates/                      # velqi-updates (Software Updates — A/B partitions & rollback)
│   └── tools/
│       ├── velqi-pkg                     # Verified static-repo .velqipkg package manager CLI
│       └── velqi-sysupdate               # Signed A/B slot system updater & rollback CLI
├── woof-distro/x86/debian/velqi/         # Velqi OS Woof-CE distro profile (Debian Bookworm i386)
│   ├── DISTRO_SPECS
│   ├── _00build.conf
│   ├── DISTRO_COMPAT_REPOS-debian-bookworm
│   ├── DISTRO_PET_REPOS
│   ├── DISTRO_PKGS_SPECS-debian-bookworm
│   ├── support/rootfs-packages.conf      # Disables legacy Puppy rootfs-packages
│   └── rootfs-skeleton/                  # Velqi init, X11, session, networking, audio & branding overrides
├── woof-code/rootfs-petbuilds/
│   └── velqi-desktop/                    # Woof-CE petbuild compiling velqi/ inside 32-bit target chroot
├── scripts/
│   ├── fetch-velqi-kernel.sh             # Fetches & trims 32-bit non-PAE Woof-CE huge kernel for VMs
│   ├── build-velqi.sh                    # Reproducible end-to-end Woof-CE ISO + QCOW2 build
│   ├── make-qcow2.sh                     # Builds dual-partition A/B + persistent data QCOW2 image
│   ├── run-qemu.sh                       # Convenience launcher for testing ISO/QCOW2 in qemu-system-i386
│   └── sign-manifest.sh                  # Ed25519 signing/verification helper (OpenSSL)
├── docs/                                 # GitHub Pages static site & package/update repository
│   ├── index.html                        # Static Velqi OS overview & downloads page
│   └── repo/
│       ├── index.json                    # Static application catalog
│       ├── index.json.sig                # Ed25519 signature (base64)
│       ├── keys/velqi-release.pub        # Public Ed25519 verification key
│       └── system/
│           ├── channel-stable.json       # Signed system update channel manifest
│           └── channel-stable.json.sig
└── .github/workflows/
    ├── velqi-build.yml                   # Reproducible ISO + QCOW2 CI build & release upload
    └── velqi-pages.yml                   # Static GitHub Pages deployment for docs/
```

---

## 3. Core OS & Kernel Decisions

- **Compat Distro**: **Debian 12 (Bookworm) `i386`**. Provides full 32-bit x86 binary packages, mature Qt5 5.15 libraries, and Inter/JetBrains Mono fonts.
- **VM-Optimized 32-bit Kernel (`zdrv`)**: `scripts/fetch-velqi-kernel.sh` pulls Woof-CE's 32-bit usrmerge huge kernel and strips bare-metal-only drivers (`amdgpu`, `nouveau`, `i915`, `infiniband`, `media/dvb`, exotic wireless firmware) while preserving **all** virtual hardware:
  - Block & Storage: `virtio_blk`, `virtio_scsi`, `ata_piix`, `ahci`, `sd_mod`, `sr_mod`, `usb-storage`, `loop`, `nvme`
  - Video / DRM: `bochs`, `cirrus`, `qxl`, `virtio-gpu`, `vmwgfx`, `simpledrm`, `vesafb`, `fbdev`
  - Networking: `virtio_net`, `e1000`, `e1000e`, `8139cp`, `8139too`, `ne2k-pci`, `pcnet32`, `vmxnet3`, `tun`, `tap`, `netfilter`
  - Audio: Full ALSA stack (`snd-intel8x0` AC97, `snd-hda-intel`, `snd-ens1370`, `snd-sb16`, `snd-usb-audio`, `snd-virtio`)
  - Input / Touch: `evdev`, `usbhid`, `hid-generic`, `virtio_input`, `psmouse`, `atkbd`, `mousedev`, USB tablet/touchscreen drivers (critical for Vectras VM on Android)
  - Filesystems: `ext4`, `ext2`, `vfat`, `exfat`, `iso9660`, `udf`, `squashfs`, `overlay`, `fuse`, `ntfs3`, `nls_*`
- **Audio**: Native ALSA with `dmix` software mixing (`/etc/asound.conf`).
- **Networking**: Lightweight `dhcpcd` + `iproute2` managed cleanly by `/etc/init.d/velqi-net`.

---

## 4. Persistent QCOW2 Layout, A/B System Updates & Rollback

The persistent QCOW2 image (built by `scripts/make-qcow2.sh`, 4 GiB sparse virtual disk) uses an MBR layout with two `ext4` partitions:

| Partition | Label | Purpose |
| :--- | :--- | :--- |
| `sda1` (512 MB) | `VELQI_SYS` | EXTLINUX bootloader (`/boot/extlinux.conf`), A/B immutable OS slots (`/slot_a/`, `/slot_b/`), active slot metadata (`/boot/active_slot`), and `/SAVESPEC` |
| `sda2` (remainder) | `VELQI_DATA` | Persistent user data via Woof-CE savefolder (`/velqisave`), Velqi Store installed apps (`/velqisave/opt/velqi/apps`), and update staging (`/velqi-updates`) |

### Boot & Rollback Mechanics
1. Both `/slot_a` and `/slot_b` hold a complete immutable OS image (`vmlinuz`, `initrd.gz`, `puppy_velqi_0.1.0.sfs`, `zdrv_velqi_0.1.0.sfs`, `manifest.json`).
2. `SAVESPEC` in `VELQI_SYS` instructs Woof-CE's `initrd` to mount `VELQI_DATA:/velqisave` as the read-write upper layer regardless of whether `slot_a` or `slot_b` booted. User data is completely decoupled from system images.
3. `velqi-sysupdate` verifies Ed25519 signatures (via `openssl pkeyutl -verify` against `/etc/velqi/keys/release.pub`) and SHA-256 hashes before writing a new release exclusively to the **inactive** slot.
4. `extlinux.conf` is updated atomically to set the new slot as `DEFAULT` while preserving the previous known-good slot as `velqi_rollback` in the boot menu.
5. `velqi-sysupdate rollback` (or choosing **Velqi OS (Rollback Previous Slot)** in the boot menu) restores the prior slot immediately without touching `VELQI_DATA`.

---

## 5. Visual Identity & Design System (`libvelqi`)

### Visual Language
- **Restrained Tonal Color System (`Velqi::Theme`)**:
  - **Default Dark Theme**: True neutral charcoal elevation ladder (`#101113` → `#16171A` → `#1B1C20` → `#202226` → `#27292F` → `#31343C`), soft off-white text (`#ECEEF2`), calm muted secondary (`#9A9FA9`), crisp `1px` hairlines (`#2D3038`). Zero navy-blue bias.
  - **Default Light Theme**: Soft warm-neutral base (`#F7F7F8` / `#F1F2F4`), crisp near-white content surfaces (`#FFFFFF`), deep neutral ink (`#181A1F`), muted secondary (`#5D626E`).
  - **7 Curated Accent Palettes**: `Sage` (`#6D9B80`, default), `Terracotta` (`#C6785A`), `Lavender` (`#9486C8`), `Sky` (`#6895C2`), `Sand` (`#B59B70`), `Graphite` (`#8C929F`), `Rose` (`#BE7B8E`).
  - **Genuine Wallpaper-Derived Dynamic Color**: `Velqi::Theme::extractWallpaperSeed()` samples the active wallpaper image via `QImage`, computes chroma-weighted dominant hue buckets, and maps them into restrained, high-contrast Light and Dark tonal palettes when `dynamic_color=true`.
- **Brand Mark & Icon System (`Velqi::Icon`)**:
  - **Velqi Brand Mark**: Original minimalist faceted geometric V-mark (`velqi-logo.svg` monochrome / `app-velqi.svg` two-tone) recognizable down to `16px`.
  - **11 Bespoke Flat-Silhouette Application Icons** (`app-*.svg`): Individually shaped flat vector silhouettes with natural forms (folder, machined gear, console window, structured tote, oscilloscope monitor, folded paper sheet, framed landscape, handheld calculator, circular timepiece, kraft box, open dual-arc update ring) — zero square background boxes, zero glossy gradients, zero decorative dots.
  - **Monochrome UI Icons**: Crisp monochromatic Material Symbols Rounded strokes strictly reserved for toolbars, navigation rails, and system controls.
- **Original Wallpapers**:
  - 6 compressed `1600×900` progressive JPEG wallpapers (`velqi-obsidian-fold.jpg`, `velqi-alabaster-fold.jpg`, `velqi-sage-mist.jpg`, `velqi-terracotta-arch.jpg`, `velqi-dusk-ridge.jpg`, `velqi-sand-dunes.jpg` — 648 KB total) with zero text, logos, or watermarks.
- **Typography & Proportions**:
  - **Inter** / **Inter Display** (`fonts-inter`) + **JetBrains Mono** (`fonts-jetbrains-mono`) with strict weight discipline: Regular (`400`) body, Medium (`500`) controls/titles, Semibold (`600`) primary headings. Verified crisp at `1024×768` and `1280×720`.
- **System Surfaces & Process Budget**:
  - `openbox` provides lightweight EWMH window management with undecorated rules for native Velqi windows.
  - `velqi-shell` is a **single resident Qt5 process** hosting `DesktopCanvas`, `VelqiShelf` (`52px` neutral bar with `32–34px` silhouette app icons and refined right status area), `AppLauncher`, `QuickSettingsPanel`, `NotificationCenter`, and `ToastPopup`.
  - `Velqi::Ipc` communicates over `/tmp/velqi-shell.sock`. Configuration lives in `~/.config/velqi/theme.conf` (with automatic migration from legacy paths in `velqi-session`).

### Shared Library (`libvelqi`) Conventions
Every native application MUST:
- Link against `velqi` (`velqi/libs/velqi`).
- Inherit its top-level window from `Velqi::Window` (`14px` rounded XShape corners, `44px` integrated header with `1px` bottom hairline, debounced resize masking, and `onVisibilityChanged(bool)` pause hook) and design a purposeful layout tailored to its domain.
- Use `Velqi::Icon::pixmap()` for monochrome UI controls and `Velqi::Icon::appPixmap()` for full-color silhouette app emblems (backed by bounded SVG byte + `QPixmapCache` raster caches).
- Source all colors exclusively from `Velqi::Theme::instance().palette()`, typography from `Velqi::Theme::instance().font(TypeRole::...)`, and rendering/animation/polling parameters from `Velqi::Performance::instance().settings()`.

---

## 6. Performance Architecture, Debloating & Adaptive Modes

- **Pure 2D XCB Raster Stack**: `.xinitrc` exports `QT_XCB_GL_INTEGRATION=none` and `/etc/X11/xorg.conf.d/10-velqi-opt.conf` disables unused `glx`/`dri`/`dri2` modules and `AutoAddGPU`, eliminating Mesa/LLVM/Z3 software 3D bloat (~177 MB uncompressed) and multi-second GLAMOR probes while preserving full 2D X11/RandR/XShape/MIT-SHM compatibility.
- **Fast Parallel Boot & Deferred Services**:
  - `etc/rc.d/rc.sysinit` replaces legacy Puppy's 30 KB sequential script with a streamlined parallel init: capped `udevd --children-max=2` (preventing 50+ MB udev-worker RSS), targeted boot-critical udev triggers with 2s settle, parallel adaptive ZRAM + VM sysctls (`velqi-perf-apply --boot`), build-time pre-generated `ldconfig` and `fontconfig` caches, and instant handoff to Xorg + `velqi-shell`.
  - `/usr/sbin/velqi-deferred-init` is triggered asynchronously by `velqi-shell` immediately after first paint to bring up DHCP (`velqi-net`), ALSA mixer defaults, Store symlinks, A/B slot confirmation, secondary VirtIO modules, and non-critical coldplug devices.
  - Userspace `initrd` stages the unmodified kernel's VirtIO storage modules (`virtio_blk`, `virtio_scsi`, `virtio_pci`) so `-drive if=virtio` boots natively without modifying the kernel, and skips slow-storage savefile retries on `pfix=ram` / CD-only live boots.
- **SquashFS & Adaptive ZRAM**:
  - Main SFS uses `zstd` (`-Xcompression-level 15 -b 256K`) for fast single-threaded decompression on QEMU TCG & ARM64 with strong size reduction (overridable via `VELQI_SFSCOMP`).
  - `velqi-perf-apply` configures `zram0` with the kernel's fast `lzo-rle` backend sized adaptively to available RAM (75% at 256 MB, 60% at 512 MB, 50% at 1–2 GB, capped at 1024 MB for 4–8 GB) plus `vm.page-cluster=0` and RAM-tiered `vm.swappiness`.
- **Adaptive Performance Modes (`Velqi::Performance`)**:
  - Automatically detects RAM, CPU cores/model, virtualization/TCG emulation, graphics renderer, and battery state, exposing **Automatic**, **Ultra Lite**, **Power Saver**, **Balanced**, and **Performance** modes (user-overridable in **Settings → Performance**, persisted in `~/.config/velqi/performance.conf`).
  - Dynamically tunes animations, smooth scaling, antialiasing, deferred resize masks, icon/thumbnail cache limits, and monitor/shell polling intervals without altering Velqi's visual design.

---

## 7. Software Distribution (GitHub Releases + GitHub Pages)

- **Zero backend server required**.
- Static catalog URL: `https://<owner>.github.io/<repo>/repo/index.json` (overridable via `/etc/velqi/repo.conf`).
- Signature verification: Every `index.json` and `channel-stable.json` has a companion `.sig` file verified with `openssl pkeyutl -verify -pubin -inkey /etc/velqi/keys/release.pub -rawin`.
- **`.velqipkg` Format**: `.tar.xz` archive containing `manifest.json` + `files/` extracted into `/opt/velqi/apps/<id>/`, with symlinks in `/usr/local/bin/` and `.desktop` entries in `/usr/local/share/applications/velqi-app-<id>.desktop`.

---

## 8. Building & Testing Locally

### Build Native Desktop & Apps Only (Fast Iteration on Host)
```bash
cmake -S velqi -B build-velqi -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-velqi
```

### Build Full Bootable 32-bit x86 Velqi OS ISO & Persistent QCOW2
```bash
./scripts/build-velqi.sh
```
Outputs are placed in `out/`:
- `out/velqi-<version>-x86.iso` (+ `.sha256`)
- `out/velqi-<version>-x86.qcow2` (+ `.sha256`)

### Boot in QEMU (Standard, VirtIO, or Vectras Dimensity 6400 Profile)
```bash
./scripts/run-qemu.sh --iso out/velqi-0.1.0-x86.iso --ram 512 --cpus 2
./scripts/run-qemu.sh --qcow2 out/velqi-0.1.0-x86.qcow2 --ram 1024 --cpus 2 --virtio
./scripts/run-qemu.sh --qcow2 out/velqi-0.1.0-x86.qcow2 --vectras
```
