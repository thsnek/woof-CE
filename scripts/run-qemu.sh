#!/usr/bin/env bash
# Launch Velqi OS 0.2.0 ISO or persistent QCOW2 in QEMU (x86_64 or x86, Legacy BIOS or UEFI OVMF)
set -euo pipefail

ARCH="x86_64"
ISO=""
QCOW2=""
EXTRA_DISK=""
RAM=2048
CPUS=2
VIRTIO=0
UEFI=0
VECTRAS=0
VNC=""

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="$2"; shift 2 ;;
        --iso) ISO="$2"; shift 2 ;;
        --qcow2) QCOW2="$2"; shift 2 ;;
        --disk) EXTRA_DISK="$2"; shift 2 ;;
        --ram) RAM="$2"; shift 2 ;;
        --cpus) CPUS="$2"; shift 2 ;;
        --virtio) VIRTIO=1; shift ;;
        --uefi) UEFI=1; shift ;;
        --vectras) VECTRAS=1; ARCH="x86"; RAM=1024; CPUS=2; VIRTIO=1; shift ;;
        --vnc) VNC="$2"; shift 2 ;;
        *) echo "Usage: $0 [--arch x86_64|x86] [--iso file] [--qcow2 file] [--disk extra.qcow2] [--ram MB] [--cpus N] [--virtio] [--uefi] [--vectras] [--vnc :N]" >&2; exit 1 ;;
    esac
done

QEMU_BIN="qemu-system-x86_64"
CPU_MODEL="qemu64"
if [ "$ARCH" = "x86" ] || [ "$ARCH" = "i686" ]; then
    QEMU_BIN="qemu-system-i386"
    CPU_MODEL="pentium3"
fi

ARGS=(
    -m "$RAM"
    -smp "$CPUS"
    -cpu "$CPU_MODEL"
    -vga std
    -device usb-ehci
    -device usb-tablet
    -audiodev none,id=snd0
    -device AC97,audiodev=snd0
)

if [ "$UEFI" -eq 1 ]; then
    OVMF_CODE="/usr/share/OVMF/OVMF_CODE_4M.fd"
    [ -f "$OVMF_CODE" ] || OVMF_CODE="/usr/share/OVMF/OVMF_CODE.fd"
    ARGS+=(-drive "if=pflash,format=raw,readonly=on,file=${OVMF_CODE}")
fi

if [ "$VIRTIO" -eq 1 ]; then
    ARGS+=(-netdev user,id=net0 -device virtio-net-pci,netdev=net0)
else
    ARGS+=(-netdev user,id=net0 -device e1000,netdev=net0)
fi

if [ -n "$ISO" ]; then
    ARGS+=(-cdrom "$ISO" -boot d)
fi
if [ -n "$QCOW2" ]; then
    if [ "$VIRTIO" -eq 1 ]; then
        ARGS+=(-drive "file=${QCOW2},format=qcow2,if=virtio,cache=writeback")
    else
        ARGS+=(-drive "file=${QCOW2},format=qcow2,if=ide")
    fi
fi
if [ -n "$EXTRA_DISK" ]; then
    ARGS+=(-drive "file=${EXTRA_DISK},format=qcow2,if=ide")
fi
if [ -n "$VNC" ]; then
    ARGS+=(-vnc "$VNC")
else
    ARGS+=(-display gtk)
fi

exec "$QEMU_BIN" "${ARGS[@]}"
