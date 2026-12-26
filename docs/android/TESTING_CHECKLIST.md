# Velqi Desktop for Android — Physical Device Testing Checklist

> [!IMPORTANT]
> Automated tests, ARM64 ELF binary compilation/verification, PulseAudio playback tests, and multi-resolution X11 UI screenshots were verified on the Linux development host and inside a Debian Bookworm ARM64 `qemu-aarch64-static` chroot. **Physical Android device behavior must be verified directly on real Android hardware using the checklist below before any public release.**

## Device Information to Record
- **Device Model / SoC**: `_______________________`
- **Android Version / API**: `_______________________`
- **RAM / Free Storage**: `_______________________`
- **Termux Source & Version** (F-Droid / GitHub): `_______________________`
- **Termux:X11 Build**: `_______________________`
- **Runtime Tested**: `[ ] proot (Debian ARM64)` / `[ ] native (Termux $PREFIX)`

---

## 1. Installation & First-Time Setup
- [ ] Single-command `install-velqi-android.sh` completes cleanly on ARM64 without root
- [ ] Interrupted installation (Ctrl+C mid-install) resumes cleanly on re-run
- [ ] `install-velqi-android.sh --repair` verifies all core binaries with 0 missing items
- [ ] `velqi-start` launches Termux:X11, PulseAudio, and Velqi Desktop automatically
- [ ] Android First-Time Setup (`velqi-setup`) completes in **portrait** and **landscape** with touch input
- [ ] Setup preferences persist across `velqi-stop` → `velqi-start` and setup does **not** repeat

## 2. Touch Mode, Mouse Mode & Responsive Layouts
- [ ] Switching Touch ↔ Mouse mode in Quick Settings updates shelf, window headers, and open apps live without restart
- [ ] Portrait phone screen: no clipped windows, overlapping shelf icons, or off-screen dialogs
- [ ] Rotating device Portrait ↔ Landscape re-layouts desktop canvas, shelf, and open windows cleanly
- [ ] Tablet / External HDMI display: desktop scales cleanly and Mouse Mode supports traditional window resizing & snapping
- [ ] Long-press on desktop opens context menu in Touch Mode; right-click opens context menu in Mouse Mode
- [ ] Kinetic touch scrolling works smoothly in Launcher, Settings, Files, and Store

## 3. Input, Keyboard & Clipboard
- [ ] Android virtual keyboard (IME) types accurately into Terminal, Notes, and Firefox address bar
- [ ] Shelf / Quick Settings keyboard button and Termux:X11 toolbar toggle IME reliably
- [ ] External Bluetooth/USB keyboard types with selected layout and supports `Ctrl+C`, `Ctrl+V`, `Ctrl+Q`, `Super+Arrow`
- [ ] External Bluetooth/USB mouse moves cursor, hovers, scrolls, and right-clicks properly
- [ ] Bidirectional clipboard sync works with Termux:API (`velqi-android-clipboard status` reports `available=true`)

## 4. Android Shared Storage & Audio
- [ ] `termux-setup-storage` links Downloads, Documents, Pictures, Music, and Videos into **Velqi Files → Android Storage**
- [ ] Opening, copying, and **Export to Android Downloads** works within scoped storage permissions
- [ ] External SD card / USB OTG storage (if present) appears readably in Files
- [ ] `velqi-android-audio test` produces audible chime through device speakers
- [ ] Volume slider and mute toggle in Quick Settings & Settings control audio output
- [ ] Audio routes cleanly to connected Bluetooth headphones/speakers

## 5. Applications, Browser, Store & Updates
- [ ] Default browser (`firefox-esr` / `firefox`) renders modern HTTPS websites, tabs, downloads, and video playback
- [ ] Preinstalled lightweight games (`gnome-2048`, `gnome-mines`, `gnome-sudoku`) launch and respond to touch/mouse
- [ ] **Velqi Store** lists only compatible ARM64 packages (no PC drivers or x86 packages) and installs/removes a package cleanly
- [ ] **Settings → About** displays real Android version, device model, ARM64 cores, separated Host RAM vs Velqi Session RAM, and renderer
- [ ] **System Monitor** accurately handles Android `/proc` permissions without crashing or faking values
- [ ] **Session Menu** locks session, restarts desktop, and stops session cleanly without attempting Android reboot/shutdown
- [ ] `velqi-android-update apply` & `rollback` preserve all personal files in `~/`
- [ ] `velqi-stop` leaves zero orphaned `velqi-*`, `openbox`, or `termux-x11` processes
- [ ] Idle battery drain & Android Phantom Process Killer stability verified over 30+ minutes
