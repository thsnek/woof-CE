# Velqi OS — Browser Edition (Client-Side x86 Emulation)

Velqi OS is a real Linux operating system, not a web-UI mockup. The browser edition runs the **actual 32-bit x86 (`velqi-0.2.0-x86.iso`)** bootable image inside a WebAssembly x86 emulator such as **v86**.

## Recommended Browser Emulation Parameters (v86)

- **Image**: `velqi-0.2.0-x86.iso` (32-bit x86 / i686 edition; 64-bit `x86_64` is not supported by v86)
- **Memory**: `512 MB` (`memory_size: 512 * 1024 * 1024`, minimum `256 MB` with reduced performance)
- **VGA Memory**: `16 MB` (`vga_memory_size: 16 * 1024 * 1024`)
- **ACPI**: Enabled (`acpi: true`)
- **Boot Order**: CD-ROM first (`boot_order: 0x123`)
- **Performance Mode**: Velqi OS automatically detects software x86 emulation and activates **Ultra Lite** mode (`animations=off`, reduced polling, ZRAM enabled).

> Note: Browser-based x86 emulation is substantially slower than native hardware or native QEMU. Use `velqi-0.2.0-x86_64.iso` / `.qcow2` on PCs and `velqi-0.2.0-x86.qcow2` on Vectras VM (Android) for daily use.
