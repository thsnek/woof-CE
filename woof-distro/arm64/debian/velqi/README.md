# Velqi OS — ARM64 / AArch64 Future Architecture Scaffolding

**Status: Not yet supported (scaffolding only — no bootable ARM64 image is claimed or shipped in 0.2.0).**

## Requirements for Full ARM64 Support

1. **Kernel & Firmware**: Provide a verified 64-bit ARM64 (`aarch64`) Linux kernel (`Image`) with ACPI + Device Tree support for QEMU `virt`, Raspberry Pi, and ARM64 laptops, plus `zdrv` modules.
2. **Woof-CE `initrd` & Bootloader**: Build `initrd-progs` statically for `aarch64` and generate UEFI `EFI/BOOT/BOOTAA64.EFI` via `grub-efi-arm64-bin`.
3. **Userspace (`arm64` Debian Bookworm)**: Mirror `woof-distro/x86_64/debian/velqi/DISTRO_PKGS_SPECS-debian-bookworm` with `DISTRO_TARGETARCH='arm64'` and `DBIN_ARCH=arm64`, compiling `velqi-desktop` inside an `arm64` chroot (`qemu-aarch64-static` or native ARM64 runner).
4. **Verification Gate**: ARM64 support must not be advertised until an actual `velqi-*-arm64.iso` / `.qcow2` builds, boots under `qemu-system-aarch64 -M virt` with UEFI (`AAVMF`), and passes all functional tests.
