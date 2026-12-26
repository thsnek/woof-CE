# Velqi Desktop on Android — Troubleshooting Guide

## 1. `[Process completed (signal 9)]` on Android 12 / 13 / 14+

Android's **Phantom Process Killer** terminates child processes when a single app spawns more than 32 background processes (common when running a browser + desktop).

**Fix (no root required):**
- On **Android 14+**: Enable **Developer Options → Disable child process restrictions**.
- On **Android 12–13** (one-time ADB command from a PC or Wireless Debugging):
  ```bash
  adb shell "/system/bin/device_config set_sync_disabled_for_tests persistent"
  adb shell "/system/bin/device_config put activity_manager max_phantom_processes 2147483647"
  ```
- Also set **Android Settings → Apps → Termux → Battery → Unrestricted** and **Termux:X11 → Battery → Unrestricted**.

---

## 2. Black Screen or Blank Canvas in Termux:X11

1. Confirm the **Termux:X11 Android APK** is installed and matches your Termux `termux-x11-nightly` package.
2. Check session logs in Termux:
   ```bash
   cat ~/.local/share/velqi/logs/session.log
   cat ~/.local/share/velqi/logs/termux-x11.log
   ```
3. If your device GPU has issues with VirGL, force software rendering:
   ```bash
   velqi-stop
   velqi-start --software
   ```
4. If a previous session crashed or was killed by Android, clear stale locks:
   ```bash
   velqi-android-ctl recover
   velqi-start
   ```

---

## 3. No Sound / Audio Stuttering

1. Verify PulseAudio status and play a test tone:
   ```bash
   velqi-android-audio status
   velqi-android-audio test
   ```
2. Restart the Termux PulseAudio bridge:
   ```bash
   velqi-android-audio restart
   ```
3. Check Android media volume buttons and confirm Bluetooth headphones are connected in **Android Bluetooth Settings** (Android routes PulseAudio output automatically to connected Bluetooth audio devices).

---

## 4. Android Shared Storage Folders Missing in Velqi Files

Velqi respects Android scoped storage and reads shared folders via Termux's storage link (`~/storage/*`).
Run in Termux and tap **Allow** on the Android permission prompt:
```bash
termux-setup-storage
```
Then restart Velqi Desktop (`velqi-android-ctl restart-desktop`) or reopen **Velqi Files**.

---

## 5. On-Screen Keyboard or Clipboard Sync Not Working

- **Virtual Keyboard**: Open **Termux:X11 Preferences** and enable **Show additional keyboard** / **Toggle soft keyboard with back button**, or swipe down from the top of Termux:X11 to reveal the keyboard icon.
- **Clipboard Sync**: Install the **Termux:API** Android app from F-Droid (matching your Termux source) and install the CLI bridge in Termux:
  ```bash
  pkg install termux-api xclip
  velqi-android-clipboard status
  ```

---

## 6. Interrupted Installation or Broken Update

- Resume or repair an interrupted installation:
  ```bash
  bash android/install-velqi-android.sh --repair
  ```
- Roll back a broken desktop update using the automatic pre-update snapshot:
  ```bash
  velqi-android-update rollback
  ```
