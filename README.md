<p align="center">
  <img src="velqi/assets/icons/app-velqi.svg" width="104" alt="" />
</p>

<h1 align="center">Velqi OS</h1>

<p align="center">
  A lightweight Linux distribution with a native C++ and Qt desktop.<br />
  <strong>Android beta</strong> &nbsp; · &nbsp; <strong>PC pre-alpha</strong> &nbsp; · &nbsp; Based on Puppy Linux
</p>

<p align="center">
  <a href="https://velqios.dev/"><strong>Website</strong></a> &nbsp; · &nbsp;
  <a href="https://github.com/thsnek/velqios/releases">Releases</a>
  &nbsp; · &nbsp; <a href="#downloads">Downloads</a> &nbsp; · &nbsp;
  <a href="#try-it-in-qemu">Run in QEMU</a> &nbsp; · &nbsp;
  <a href="#build-from-source">Build from source</a> &nbsp; · &nbsp;
  <a href="https://discord.gg/msG5EsXRFa">Discord</a>
</p>

> [!WARNING]
> Velqi OS is fully vibecoded (AI-generated). Android is in beta;
> PC builds are pre-alpha. Expect bugs, security vulnerabilities
> and stability issues. Back up your data, and test PC builds in
> a virtual machine first.

[![Velqi OS in dark mode with the application launcher open above the shelf](.github/readme/launcher.webp)](.github/readme/launcher.webp)

Velqi OS is a fork of Puppy Linux that runs on Android phones (recommended) and as a bootable system for PCs and virtual machines. The desktop, shelf, launcher and Quick Settings share a single process. Open Files, take notes or use the terminal, then switch themes and match the desktop colors to your wallpaper.

## Downloads

### Android · ARM64 — Recommended · Beta

[VelqiOS Desktop 0.2.4 (build 206)](https://github.com/thsnek/velqios/releases/tag/android-v0.2.4) is the main target: developed and tested daily on a real phone, no root required. Install the [APK · 42.0 MB](https://github.com/thsnek/velqios/releases/download/android-v0.2.4/velqi-desktop-0.2.4-arm64-206.apk) (Android 10+); first setup downloads the ~366 MB Linux runtime. Signed OTA updates with rollback and repair are built into Velqi Settings. A Termux + Termux:X11 edition is also available — see the [Android install guide](docs/android/INSTALL.md).

### PC · x86_64 and x86 — Pre-alpha

PC builds are QEMU-tested only; physical hardware compatibility is unverified and the installer erases the destination disk. Try them in a VM.

[Velqi OS 0.2.1 Revision 2](https://github.com/thsnek/velqios/releases/tag/v0.2.1-r2) is an early pre-alpha based on Puppy Linux’s Woof-CE and Debian 12 (Bookworm). Both editions use Linux 6.18.71, Qt 5, X11 and Openbox.

| CPU | Live ISO and installer | Persistent VM disk |
| :--- | :--- | :--- |
| x86_64 / AMD64 (64-bit) | [ISO · 463.0 MB](https://github.com/thsnek/velqios/releases/download/v0.2.1-r2/velqi-0.2.1-x86_64.iso) | [QCOW2 · 906.6 MB](https://github.com/thsnek/velqios/releases/download/v0.2.1-r2/velqi-0.2.1-x86_64.qcow2) |
| x86 / i686 (32-bit) | [ISO · 477.6 MB](https://github.com/thsnek/velqios/releases/download/v0.2.1-r2/velqi-0.2.1-x86.iso) | [QCOW2 · 935.7 MB](https://github.com/thsnek/velqios/releases/download/v0.2.1-r2/velqi-0.2.1-x86.qcow2) |

Choose one image and download [SHA256SUMS](https://github.com/thsnek/velqios/releases/download/v0.2.1-r2/SHA256SUMS) to the same directory. On Linux, run `sha256sum --check --ignore-missing SHA256SUMS` and confirm that your image is listed as **OK**. The sizes above are download sizes. Each QCOW2 provides a 6 GiB virtual disk shared between the OS and user data.

## What changed in 0.2.1

- The live ISO opens a movable, resizable welcome window with **Try Velqi OS** and **Install Velqi OS**. A labeled desktop icon lets you install later. Disk boots have a separate first-time setup wizard.
- About groups system details and includes expandable technical information and **Copy System Info**. The desktop also has updated keyboard focus indicators, locale configuration and refresh rate detection.
- Velqi Store filters packages by architecture and shows versions, dependencies, download sizes and installed status. The launcher and Store now have a Games category.
- Solitaire, Minesweeper, Sudoku and Nibbles (Snake) come preinstalled.

[Changelog](docs/releases/0.2.1.md) · [Known issues](docs/releases/0.2.1-known-issues.md) · [VM test results](https://github.com/thsnek/velqios/actions/runs/51922167036)

<details>
<summary><strong>See light mode and wallpaper settings</strong></summary>

[![Appearance settings showing the light theme, wallpaper colors and six wallpapers](.github/readme/settings.webp)](.github/readme/settings.webp)

</details>

## Try it in QEMU

Install QEMU for x86 with GTK display support. Clone this repository and put the verified image in the new directory.

```sh
git clone --branch testing https://github.com/thsnek/velqios.git
cd velqios
```

For a temporary live session, choose **Try Velqi OS** after boot.

```sh
./scripts/run-qemu.sh --arch x86_64 --iso velqi-0.2.1-x86_64.iso
```

To keep files and settings, boot the prebuilt virtual disk instead.

```sh
./scripts/run-qemu.sh --arch x86_64 --qcow2 velqi-0.2.1-x86_64.qcow2
```

For 32-bit images, replace both occurrences of `x86_64` in the chosen command with `x86`. The [launcher](scripts/run-qemu.sh) defaults to 2 virtual CPUs, 2 GiB RAM and standard VGA. These are the tested CPU count and memory allocation. Minimum RAM remains unverified.

### Test the installer

**Guided installation erases the selected disk.** Back up important data and attach only a disposable blank disk. With the 64-bit ISO and QEMU utilities installed, create a new disk in a directory where `blank.qcow2` does not already exist.

```sh
qemu-img create -f qcow2 blank.qcow2 8G
./scripts/run-qemu.sh --iso velqi-0.2.1-x86_64.iso --disk blank.qcow2
```

Select **Install Velqi OS**, choose the blank disk, review the configuration and confirm. After installation, shut down the VM and boot without the ISO.

```sh
./scripts/run-qemu.sh --qcow2 blank.qcow2
```

Both architectures passed graphical installation, independent BIOS boot, restart, preference persistence and shutdown in QEMU. The x86_64 keyboard test for Try passed on retry. Earlier builds showed intermittent restart failures. Both prebuilt disks reached setup under OVMF UEFI. Full-image tests ran offline. Online upgrades, completing setup and physical hardware compatibility still need testing.

## Editions and architecture roadmap

| Edition | How it runs | Status |
| :--- | :--- | :--- |
| **Velqi OS (PC)** | Bootable Linux distribution for PCs and virtual machines | 0.2.1 pre-alpha |
| **VelqiOS Desktop (Android)** | [Standalone ARM64 APK](docs/android/APK_INSTALL_AND_RECOVERY.md) or [Termux:X11](docs/android/INSTALL.md) | 0.2.4 beta (build 206) |
| **Velqi Web** | The full OS in a browser through emulation | Planned |

Android ARM64 is the primary target; PC images are x86_64 and x86.

## Build from source

### Desktop and apps

For desktop development, use a Linux host with a C++17 compiler, CMake, Ninja, pkg-config, Qt 5 development libraries (including SVG and X11 Extras), and the X11 and Xext development headers.

```sh
cmake -S velqi -B build-velqi -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-velqi
```

### Bootable images

Use a disposable Ubuntu 24.04 build VM. The [full build script](scripts/build-velqi.sh) runs with root privileges and changes system shell links. Follow the dependency setup in the [build workflow](.github/workflows/velqi-build.yml), then run from the repository root.

```sh
sudo -E ./scripts/build-velqi.sh --arch x86_64
sudo -E ./scripts/build-velqi.sh --arch x86
```

The build writes the ISO, QCOW2 and checksum files to `out/`. See the [architecture guide](AGENTS.md) for the boot sequence, performance modes and A/B update design.

## Where to contribute

| Area | Source |
| :--- | :--- |
| Shell, lock screen and session | [velqi/desktop](velqi/desktop/) |
| Native applications | [velqi/apps](velqi/apps/) |
| Shared widgets, icons and theme logic | [velqi/libs/velqi](velqi/libs/velqi/) |
| Wallpapers and artwork | [velqi/assets](velqi/assets/) |
| Package management and system updates | [velqi/tools](velqi/tools/) |
| 64-bit distribution profile | [x86_64](woof-distro/x86_64/debian/velqi/) |
| 32-bit distribution profile | [woof-distro/x86/debian/velqi](woof-distro/x86/debian/velqi/) |

When [reporting a bug](https://github.com/thsnek/velqios/issues), include the build version, image type, hardware or VM settings, and steps to reproduce it.

---

Built on [Puppy Linux](https://puppylinux-woof-ce.github.io/) and [Woof-CE](https://github.com/puppylinux-woof-CE/woof-CE). See the [original Woof-CE guide](WOOF-CE.md) and [repository license](LICENSE).
