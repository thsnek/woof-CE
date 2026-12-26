# Installing Velqi Desktop on Android (Termux + Termux:X11)

Run **Velqi Desktop 0.2.3** natively on ARM64 Android phones, tablets, and external displays — **no root, no Magisk, no custom kernel, and no QEMU virtual machine**.

---

## Requirements

- **Device**: 64-bit ARM64 (`aarch64`) Android device running **Android 8.0 (API 26) or newer**
- **RAM**: 4 GiB+ recommended (2 GiB supported in Ultra Lite / Power Saver mode)
- **Free Storage**: ~1.4 GiB for recommended PRoot mode (~700 MiB for Native Termux mode)
- **Required Android Apps** (install from **F-Droid** or official **GitHub Releases** — **do NOT use the outdated Google Play Store build of Termux**):
  1. **Termux** ([F-Droid](https://f-droid.org/packages/com.termux/) / [GitHub](https://github.com/termux/termux-app/releases))
  2. **Termux:X11** ([GitHub Releases](https://github.com/termux/termux-x11/releases))
  3. *(Optional, for Android ↔ Velqi clipboard sync and battery readout)* **Termux:API** ([F-Droid](https://f-droid.org/packages/com.termux.api/))

---

## Install from the release tag

Open **Termux** and run:

```bash
pkg install git
git clone --depth 1 --branch android-v0.2.3 https://github.com/thsnek/velqios.git
cd velqios
bash android/install-velqi-android.sh --runtime proot
```

### Installation Options

- **Recommended prebuilt ARM64 mode** (default — instant binary install, full Firefox ESR & games catalog):
  ```bash
  bash android/install-velqi-android.sh --runtime proot
  ```
- **Zero-PRoot Native Termux mode** (compiles and runs directly in `$PREFIX`):
  ```bash
  bash android/install-velqi-android.sh --runtime native
  ```
- **Install from a downloaded local ARM64 bundle**:
  ```bash
  bash android/install-velqi-android.sh --bundle ~/storage/downloads/velqi-desktop-android-0.2.3-arm64.tar.gz
  ```
- **Repair or resume an interrupted installation**:
  ```bash
  bash android/install-velqi-android.sh --repair
  ```

---

## Starting & Stopping Velqi Desktop

### Start Velqi Desktop
```bash
velqi-start
```
This automatically starts PulseAudio, optional VirGL GPU acceleration (with automatic software fallback), Termux:X11 `:0`, the clipboard bridge (if Termux:API is installed), opens the **Termux:X11** app, and launches Velqi Desktop (including First-Time Setup on your first launch).

Optional flags:
- `velqi-start --software` — Force pure software rendering (if your GPU driver has VirGL issues)
- `velqi-start --virgl` — Request VirGL hardware acceleration

### Stop Velqi Desktop Safely
Either tap **Session → Stop Velqi Session** inside Velqi Desktop, or run in Termux:
```bash
velqi-stop
```
All personal files in `~/` and settings in `~/.config/velqi` are preserved.

---

## Recommended Android Setup Tips

1. **Prevent Android from killing Termux in the background**:
   - Go to **Android Settings → Apps → Termux → Battery → Unrestricted** (and repeat for **Termux:X11**).
   - On **Android 12–14**, if Android terminates background sessions with `[Process completed (signal 9)]`, disable the Phantom Process Killer restriction (see [TROUBLESHOOTING.md](TROUBLESHOOTING.md)).
2. **Termux:X11 Display Preferences**:
   - Open **Termux:X11 → Preferences → Display resolution mode → Native** (or **Scaled** for small phone screens).
   - Enable **Show additional keyboard** or **Prefer scancodes when possible** for external Bluetooth/USB keyboards.
3. **Android Shared Storage**:
   - Run `termux-setup-storage` (or grant permission during Velqi First-Time Setup) so **Downloads, Documents, Pictures, Music, and Videos** appear in **Velqi Files → Android Storage**.

---

## Updating & Uninstalling

- **Check & apply desktop updates** (preserves all personal files and creates an automatic rollback snapshot):
  ```bash
  velqi-android-update check
  velqi-android-update apply
  ```
- **Rollback to previous snapshot**:
  ```bash
  velqi-android-update rollback
  ```
- **Uninstall Velqi Desktop** (keeps personal files by default; add `--purge` to remove config and snapshots too):
  ```bash
  velqi-uninstall
  ```
