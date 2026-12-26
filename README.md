<p align="center">
  <img src="velqi/assets/icons/app-velqi.svg" width="104" alt="" />
</p>

<h1 align="center">Velqi OS</h1>

<p align="center">
  A lightweight Linux distribution with a native C++ and Qt desktop.<br />
  <strong>Pre-alpha</strong> &nbsp; · &nbsp; 32-bit x86 &nbsp; · &nbsp; Based on Puppy Linux
</p>

<p align="center">
  <a href="https://velqios.dev/"><strong>Website</strong></a> &nbsp; · &nbsp;
  <a href="https://github.com/thsnek/woof-CE/releases">Releases</a> &nbsp; · &nbsp;
  <a href="#try-it-in-qemu">Run in QEMU</a> &nbsp; · &nbsp;
  <a href="#build-from-source">Build from source</a> &nbsp; · &nbsp;
  <a href="https://discord.gg/msG5EsXRFa">Discord</a>
</p>

> [!WARNING]
> Velqi OS is fully vibecoded (AI-generated) and currently in
> pre-alpha. It may contain bugs, security vulnerabilities,
> and stability issues. Testing in a virtual machine is
> strongly recommended. Do not use it as your primary OS
> or store important data without backups.

[![Velqi OS in dark mode with the application launcher open above the shelf](.github/readme/launcher.webp)](.github/readme/launcher.webp)

Velqi OS is a bootable fork of Puppy Linux for PCs and virtual machines. The desktop, shelf, launcher and Quick Settings share a single process. Open Files, take notes or use the terminal, then switch themes and match the desktop colors to your wallpaper.

**Pre-alpha status** · The current build has no bundled browser. Network settings show connection details and can renew an IP address, but Wi-Fi selection and Bluetooth pairing are still missing. The desktop and apps will change before release.

## Current build

| Component | Pre-alpha build |
| :--- | :--- |
| Architecture | x86 / i686 (32-bit) |
| Kernel | Linux 6.18.71 |
| Base | Puppy Linux / BookwormPup32 |
| Live ISO | 122 MB · Boot a live session |
| QCOW2 | 242 MB · Keep files and settings on a 4 GiB virtual disk |

Image sizes refer to this build and may change. Check [Releases](https://github.com/thsnek/woof-CE/releases) for published images and their SHA-256 checksums.

<details>
<summary><strong>See light mode and wallpaper settings</strong></summary>

[![Appearance settings showing the light theme, wallpaper colors and six wallpapers](.github/readme/settings.webp)](.github/readme/settings.webp)

</details>

## Try it in QEMU

Install QEMU with `qemu-system-i386` on your host. Clone this repository to get the launcher, then put your image in `out/` or substitute its path below.

```sh
git clone --branch testing https://github.com/thsnek/woof-CE.git
cd woof-CE
mkdir -p out
```

**Live session** · Boot the ISO to explore the desktop.

```sh
./scripts/run-qemu.sh --iso out/velqi-0.1.0-x86.iso
```

**Persistent session** · Boot the virtual disk to keep your work between sessions.

```sh
./scripts/run-qemu.sh --qcow2 out/velqi-0.1.0-x86.qcow2
```

The [launcher](scripts/run-qemu.sh) defaults to **2 virtual CPUs, 1 GiB of RAM and standard VGA**. These are starting settings. A minimum RAM requirement has yet to be verified. Host audio output is disabled by default.

The ISO boots independently of any particular emulator. We tested it with Vectras VM on Android. For physical PCs, check hardware support first, as the [kernel packaging script](scripts/fetch-velqi-kernel.sh) leaves out some hardware drivers.

## Editions and architecture roadmap

| Edition | How it runs | Status |
| :--- | :--- | :--- |
| **Velqi OS** | Bootable Linux distribution for PCs and virtual machines | Pre-alpha |
| **Velqi Desktop** | Native Android desktop through Termux:X11 | Coming soon |
| **Velqi Web** | The full OS in a browser through emulation | Planned |

The first release targets **x86 / i686 (32-bit)**. Separate **x86_64 / AMD64** and **ARM64 / AArch64** builds are planned.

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
./scripts/build-velqi.sh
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
| Distribution profile | [woof-distro/x86/debian/velqi](woof-distro/x86/debian/velqi/) |

When [reporting a bug](https://github.com/thsnek/woof-CE/issues), include the build version, image type, hardware or VM settings, and steps to reproduce it.

---

Built on [Puppy Linux](https://puppylinux-woof-ce.github.io/) and [Woof-CE](https://github.com/puppylinux-woof-CE/woof-CE). See the [original Woof-CE guide](WOOF-CE.md) and [repository license](LICENSE).
