# Velqi Desktop for Android — Architecture & Runtime Evaluation

## 1. Design Goal

Deliver the full **Velqi Desktop 0.2.1** native C++17 / Qt5 desktop environment on **ARM64 (`aarch64`) Android** devices through **Termux** and **Termux:X11** — running **natively without root, without Magisk, without a custom kernel, and without QEMU / CPU emulation**.

---

## 2. Runtime Evaluation: Native Termux vs. Debian ARM64 PRoot

| Criterion | Native Termux (`--runtime native`) | Debian Bookworm ARM64 PRoot + Native Termux Host Services (`--runtime proot`, default) |
| :--- | :--- | :--- |
| **Execution Architecture** | Native ARM64 (`aarch64`) on Android Bionic libc | Native ARM64 (`aarch64`) inside rootless `proot-distro` (glibc) |
| **Display Server (`termux-x11`)** | **Native Termux** (zero PRoot overhead) | **Native Termux** (zero PRoot overhead) |
| **Audio (`pulseaudio` / OpenSL ES / AAudio)** | **Native Termux** (zero PRoot overhead) | **Native Termux** via `127.0.0.1` TCP bridge (zero PRoot audio overhead) |
| **GPU Acceleration (`virglrenderer-android`)** | **Native Termux** | **Native Termux** host server + Mesa `virpipe` client |
| **Syscall Overhead** | Zero `ptrace` overhead | ~10–25% on heavy fork/stat I/O (negligible during interactive X11 UI) |
| **End-User Installation** | Requires compiling C++/Qt5 on device (`cmake`/`clang`, ~90s–3m) | **Instant prebuilt ARM64 tarball** (`velqi-desktop-android-0.2.1-arm64.tar.gz`), zero on-device compilation |
| **Application & Games Ecosystem** | Termux `x11-repo` (smaller Linux desktop catalog; missing many GNOME/KDE games & office suites) | Full **Debian 12 Bookworm ARM64** repository (`firefox-esr`, `chromium`, `falkon`, `gnome-2048`, `gnome-mines`, `gnome-sudoku`, `aisleriot`, `gimp`, `mpv`, `featherpad`, `geany`, etc.) |
| **Default Browser** | Termux `firefox` (`x11-repo`) | Debian Bookworm `firefox-esr` (Gecko, actively security-maintained, works rootlessly without Chromium namespace errors) |
| **Storage Footprint** | ~700 MiB | ~1.4 GiB |

### Architectural Decision

Velqi Desktop adopts a **hybrid native-first architecture**:
1. **All performance- and latency-critical Android host services run natively in Termux** (`termux-x11 :0`, `pulseaudio` with Android OpenSL ES/AAudio sink, optional `virgl_test_server_android`, and `termux-api` clipboard sync).
2. **Both `--runtime proot` (default) and `--runtime native` are first-class supported modes** sharing the exact same `velqi/` C++17/Qt5 codebase (`libvelqi`, `velqi-shell`, `velqi-settings`, `velqi-files`, `velqi-setup`, `velqi-store`, `velqi-terminal`, `velqi-sysmon`, `velqi-notes`, `velqi-gallery`, `velqi-calc`, `velqi-clock`, `velqi-archive`, `velqi-updates`, `velqi-lock`).
3. **Zero package mixing**: `velqi-pkg` uses Debian ARM64 APT exclusively in `proot` mode and Termux `pkg`/APT exclusively in `native` mode, and strictly enforces `aarch64` / `arm64` / `all` architecture matching (rejecting `x86` / `x86_64` packages).

---

## 3. Shared Codebase & Android Adaptation Layer (`VelqiPlatform`)

All Android-specific runtime adaptation is centralized in [`velqi/libs/velqi/VelqiPlatform.{h,cpp}`](file:///home/antigravity/thsnek/woof-CE/velqi/libs/velqi/VelqiPlatform.h), preserving 100% compatibility with PC `x86` and `x86_64` Velqi OS editions:

- **Live Touch / Mouse Input Modes**: Persisted in `~/.config/velqi/input-mode.conf` and watched live via `QFileSystemWatcher`. Toggling Touch ↔ Mouse in Quick Settings or Settings immediately adapts shelf height (`56px` vs `46px`), window titlebars (`46px` vs `40px`), resize margins (`14px` vs `7px`), touch button targets (`44px+`), scrollbars (`12px` vs `7px`), `QScroller` kinetic touch scrolling, long-press context menus, and the Terminal Touch quick-key bar — with **no session restart**.
- **Honest Termux:X11 Input & Android Limitations**:
  - **Virtual Keyboard**: Android's IME keyboard is owned by the Termux:X11 Android app. Velqi exposes an accessible shelf/Quick Settings keyboard trigger (`velqi-android-osk`) that dispatches the Termux:X11 soft-keyboard broadcast or toggles `onboard`/`matchbox-keyboard` if installed, and clearly documents Termux:X11's native toolbar when neither is available.
  - **Clipboard Sync**: Requires the **Termux:API** companion app plus `pkg install termux-api xclip`. Velqi runs a low-power (2.5s poll) bridge (`velqi-android-clipboard`) when available and honestly disables sync buttons if absent.
  - **Multi-Touch Gestures**: Termux:X11 translates two-finger tap/scroll/pinch at the Android app layer; raw XInput2 multi-touch gestures beyond standard pointer/scroll events are not fabricated.
  - **SELinux `/proc` Restrictions**: Android 8+ restricts `/proc/stat` and other apps' `/proc/<pid>` entries for non-root apps. `velqi-sysmon` and the About page detect unreadable `/proc` nodes cleanly and distinguish **Android Host Memory** from **Velqi Session Memory** rather than reporting fake numbers.
  - **Hardware Controls**: Wi-Fi, Bluetooth pairing, Airplane Mode, screen brightness, and device power remain managed by Android System Settings and are intentionally omitted from Velqi Settings.
