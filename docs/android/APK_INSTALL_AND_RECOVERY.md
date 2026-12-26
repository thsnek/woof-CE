# Velqi Desktop Mobile 0.2.2

[Download the ARM64 Android release](https://github.com/thsnek/velqios/releases/tag/android-v0.2.2) · [Termux instructions](INSTALL.md) · [Update infrastructure](OTA.md)

Early pre-alpha for Android 10 or later (API 29+, target 36). The standalone app includes PRoot and an embedded display client. The Linux runtime supplies Xtigervnc, Openbox and Velqi Desktop. Root, Termux and Termux:X11 are unnecessary for this edition.

**Keep your existing 0.2.1 installation.** Earlier builds used different temporary signing keys. Velqi Desktop Mobile installs separately as dev.velqios.desktop.mobile, version code 202. Android keeps both apps' data separate. Export personal files before moving them. Uninstalling an app can erase its private files. A fresh setup does not migrate installed Debian applications.

The Mobile signing certificate has SHA-256 fingerprint
`4a73ac4146a24bef670129879909f4b67d9c80ba8e5b9ccde3a79ec738ddf7bf`.

1. Install velqi-desktop-0.2.2-arm64.apk and approve Android's installer prompt.
2. Open Velqi Desktop Mobile. Choose input and display settings and download the Linux runtime over a reliable connection. Retry to resume interrupted transfers.
3. For an offline install, download velqi-android-runtime-0.2.2-arm64.tar.gz and its SHA-256 file. Verify the checksum yourself before selecting the archive. Keep it compressed. A local file is trusted by the user. Never import an unknown archive.
4. Launch the desktop and finish Welcome Setup. In touch mode tap to click, swipe to scroll, hold briefly before dragging or long-press for a context menu. Android may intercept system shortcuts.
5. Open Android app settings and select Software Updates. A newer APK requires Android confirmation. Stop the desktop for runtime maintenance. Allow space for both the staged runtime and the existing runtime. Reopen the desktop after installation.
6. If a runtime update fails, restore the previous snapshot when available. Avoid resetting the runtime unless you have backed up your files. A reset removes installed Debian packages.

The patch archive is only for the signed updater. The desktop overlay is for Termux with Debian PRoot. Neither file is a first-install standalone runtime.
