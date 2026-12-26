# Velqi Desktop 0.2.1 — Standalone Android APK Guide

**Velqi Desktop** (`dev.velqios.desktop`, v0.2.1) packages a rootless ARM64 Linux runtime launcher, embedded X11 display engine, PulseAudio Android audio bridge, Material 3 setup wizard, and dedicated native app settings into a single Android APK — **no external Termux, Termux:X11, root access, Magisk, or QEMU CPU emulation required**.

Both the standalone APK and the existing [Termux:X11 edition](INSTALL.md) share the exact same native C++17/Qt5 desktop components from `velqi/`.

---

## 1. Specifications & Provisional Hardware Targets

| Specification | Value |
| :--- | :--- |
| **Application Name** | Velqi Desktop |
| **Package Name** | `dev.velqios.desktop` |
| **Version** | `0.2.1` (`versionCode: 201`) |
| **Minimum Android** | Android 10 (API 29) |
| **Target SDK** | Android 16 (API 36) |
| **CPU Architecture** | ARM64 (`arm64-v8a`) — native execution, no QEMU |
| **Minimum RAM (Provisional)** | 2 GB (Ultra Lite profile recommended) |
| **Recommended RAM** | 4 GB or more |
| **Recommended Free Storage** | 2 GB or more |

> [!NOTE]
> Minimum hardware requirements are provisional until verified across additional Android devices.

---

## 2. How the Standalone Runtime Works on Android 10–16

1. **Android 10–16 W^X Executable Compliance (`targetSdk 36`)**:
   - Android blocks `execve()` from writable app storage (`filesDir`) when `targetSdk >= 29`.
   - Velqi Desktop compiles `termux/proot` (v5.1.107.105, statically linked with `talloc`) and its unbundled loader with **Android NDK r29** and **16 KB page alignment (`-Wl,-z,max-page-size=16384`)**, packaging them into `jniLibs/arm64-v8a/` (`libproot.so` and `libproot-loader.so`) with `useLegacyPackaging = true` (`android:extractNativeLibs="true"`).
   - At runtime, `ProotRunner` executes `libproot.so` from the read-only `applicationInfo.nativeLibraryDir` with `PROOT_LOADER=${nativeLibraryDir}/libproot-loader.so`, `--link2symlink`, and automatic `PROOT_NO_SECCOMP=1` fallback if a device kernel rejects seccomp filters.
2. **Embedded Native X11 Display Engine (Zero Termux:X11 Dependency)**:
   - Inside the Debian 12 ARM64 runtime, `Xtigervnc` runs on a private `0600` AF_UNIX socket (`/run/velqi/x11.sock`, `-nolisten tcp`, `-AcceptSetDesktopSize=1`).
   - Inside the APK, `libvelqi_display.so` (C++17 NDK, 16 KB aligned) connects over AF_UNIX and renders `RGBA_8888` frames + `CopyRect` updates straight into Android's `ANativeWindow` (`SurfaceView`).
   - Rotating between **Portrait** and **Landscape** sends an X11 RandR `SetDesktopSize` request without recreating the Activity, restarting X11, or closing any Linux applications.
3. **Native PulseAudio → Android AudioTrack Bridge**:
   - PulseAudio streams 48 kHz 16-bit stereo PCM over `/run/velqi/audio.sock` into `libvelqi_audio.so` and Android's `AudioTrack`, routing automatically to device speakers, wired headsets, and Bluetooth audio.
4. **Shared Desktop Components & Host IPC**:
   - `velqi-shell`, `velqi-settings`, `velqi-files`, `velqi-terminal`, `velqi-store`, `velqi-sysmon`, `velqi-updates`, and all other native Velqi apps detect `VELQI_STANDALONE_APK=1` via `Velqi::Platform`.
   - Actions inside Linux (e.g., **Settings → Session & Android → Open App Settings**, shelf keyboard button, or **Stop Velqi Session**) communicate atomically via `/run/velqi/host-ipc/` back to the Android foreground service.

---

## 3. Installation Steps

1. Transfer **`velqi-desktop-0.2.1-arm64.apk`** to your ARM64 Android device and install it (allow "Install unknown apps" for your browser/file manager if prompted).
2. Open **Velqi Desktop** to run the 8-screen Material 3 first-time setup wizard:
   1. Welcome
   2. Real hardware & compatibility check
   3. Storage & runtime requirements
   4. Explained optional permissions (Notifications, Battery exemption, SAF storage folder, optional Mic/Bluetooth)
   5. Touch, Virtual Trackpad, and Mouse preferences
   6. Display, scaling, and orientation preferences
   7. **Runtime Download & Installation**:
      - **Online (GitHub Releases)**: Tap **Download Runtime** (supports HTTP Range resume, live MB/s speed, SHA-256 verification, and per-stage retry).
      - **Offline / Pre-release Testing**: Transfer `velqi-android-runtime-0.2.1-arm64.tar.gz` to your device and tap **Import Local .tar.gz**.
   8. Tap **Launch Desktop**.
3. On all subsequent launches, tapping **Velqi Desktop** opens or resumes your desktop immediately with no dashboard.

---

## 4. Accessing Native Android App Settings

There are three ways to open **Velqi Desktop App Settings** (`AppSettingsActivity`):
1. **Home screen launcher shortcut**: Long-press the **Velqi Desktop** app icon on your Android home screen and tap **App settings**.
2. **Inside Velqi Desktop**: Open **Settings → Session & Android → Open App Settings** (or tap the gear icon in the collapsible keyboard toolbar).
3. **Session notification**: Pull down the Android notification shade while Velqi Desktop is running and tap **Settings**.

---

## 5. Updates, Repair, Backup & Recovery

- **Updates**: Open **App Settings → Updates → Check Updates** to query GitHub Releases for newer APK or ARM64 runtime versions. Runtime updates extract to a staging directory and swap atomically while preserving `/root` personal files and keeping the previous snapshot in `rootfs.prev` for one-tap **Rollback Snapshot**.
- **Repair Installation**: Open **App Settings → Repair installation** to verify `libproot.so`, `libproot-loader.so`, `Xtigervnc`, `openbox`, and Velqi binaries, and reinstall from GitHub Releases or a local `.tar.gz` without deleting personal files.
- **Export & Restore User Data**: Open **App Settings → Export & restore user data** to save or restore `/root` and `~/.config/velqi` as a standard `.tar.gz` archive via Android's document picker.
- **Reset Runtime**: Open **App Settings → Reset runtime** (requires explicit confirmation; lets you choose whether to keep personal files in `/root`).

---

## 6. Known Limitations & Compatibility Notes

1. **Android 12–16 Phantom Process Killer**: On devices with strict background process limits, Android may terminate child processes (`signal 9`) if battery optimization is enabled or if too many background processes run simultaneously. Granting **Unrestricted Battery** in Setup / App Settings significantly improves background longevity; if needed on Android 12–14+, disable child-process monitoring via Developer Options ("Disable child process restrictions").
2. **Graphics Acceleration**: Software rendering is enabled by default for reliability and smooth performance across Mali and Adreno GPUs (verified fast on Moto G77 / Android 16 via Termux:X11). VirGL is marked experimental.
3. **Android Scoped Storage**: Rootless Android apps only access folders explicitly authorized by the user through Android Storage Access Framework (SAF) or readable public storage paths.
4. **SELinux `/proc` Restrictions**: Non-root Android 8+ apps cannot read host `/proc/stat` or `/proc/net/dev`; Velqi System Monitor surfaces these honestly rather than fabricating metrics.
5. **Pre-Release Runtime URL**: Until an official GitHub Release tag (`v0.2.1`) publishes `velqi-android-runtime-0.2.1-arm64.tar.gz`, use the **Import Local .tar.gz** option in Setup or Updates, or point **Updates → Release manifest URL** to your release feed.

---

## 7. Physical Device Testing Checklist (Android 10–16)

> [!IMPORTANT]
> The APK, 16 KB-aligned ARM64 PRoot binaries, C++17 NDK JNI libraries, and JVM unit tests were compiled and verified on the Linux build host. **Physical Android installation and interactive verification must be completed on a real ARM64 Android device (such as the Moto G77 running Android 16) before merging or publishing a release.**

- [ ] Install `velqi-desktop-0.2.1-arm64.apk` on physical ARM64 Android 10–16 device (verify APK signature accepted cleanly).
- [ ] Verify first launch opens the 8-screen Material 3 Setup Wizard (no crash, clean light/dark Velqi theme, real hardware values on Screen 2).
- [ ] Verify optional permissions can be skipped and Notifications / Battery / SAF Storage prompts work as explained.
- [ ] Test Runtime Installation via **Import Local .tar.gz** (and GitHub Releases once published): verify live progress, speed, SHA-256 verification, and interruption/retry recovery.
- [ ] Tap **Launch Desktop** and confirm `libproot.so` + `Xtigervnc` + `openbox` + `velqi-shell` start cleanly with zero black screen.
- [ ] Close/background the app and tap the **Velqi Desktop** launcher icon again: verify it resumes the running desktop directly with NO dashboard and NO duplicate X11 server.
- [ ] Long-press the **Velqi Desktop** launcher icon: verify the **App settings** shortcut appears and opens `AppSettingsActivity`.
- [ ] Rotate device **Portrait ↔ Landscape** with an app (e.g., Files or Firefox ESR) open: verify the desktop resizes live without restarting the session or closing the app.
- [ ] Test **Direct Touch** (tap, drag, long-press right-click, 2-finger scroll), **Virtual Trackpad** (cursor movement, tap click, double-tap drag, 2-finger scroll/right-click), and **Physical Mouse/Keyboard** (hover, wheel, shortcuts).
- [ ] Test Android soft keyboard typing (IME) + collapsible keyboard toolbar (`Esc`, `Tab`, `Ctrl`, `Alt`, `Super`, arrows).
- [ ] Test bidirectional Android ↔ Velqi Desktop clipboard copy/paste.
- [ ] Test audio playback inside Firefox ESR or Settings → Audio test tone through device speakers and Bluetooth audio.
- [ ] Open Linux **Settings → Session & Android → Open App Settings** and verify native `AppSettingsActivity` opens cleanly.
- [ ] Test **Export User Data** → **Repair Installation** → **Stop Session** via notification Stop button (verify zero lingering PRoot/X11 processes).
