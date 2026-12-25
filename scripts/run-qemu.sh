#!/usr/bin/env bash
# Launch Velqi OS ISO or persistent QCOW2 in QEMU (32-bit x86, VirtIO & Vectras-optimized)
set -euo pipefail

MODE="qcow2"
IMAGE=""
RAM="1024"
CPUS="2"
VIRTIO="0"
VECTRAS="0"
HEADLESS="0"
VNC=""

while [ $# -gt 0 ]; do
    case "$1" in
        --iso)       MODE="iso"; IMAGE="$2"; shift 2 ;;
        --qcow2)     MODE="qcow2"; IMAGE="$2"; shift 2 ;;
        --ram)       RAM="$2"; shift 2 ;;
        --cpus)      CPUS="$2"; shift 2 ;;
        --virtio)    VIRTIO="1"; shift ;;
        --vectras)   VECTRAS="1"; VIRTIO="1"; RAM="${RAM:-1024}"; CPUS="2"; shift ;;
        --headless)  HEADLESS="1"; shift ;;
        --vnc)       VNC="$2"; shift 2 ;;
        -h|--help)
            echo "Usage: $0 [--iso <file.iso> | --qcow2 <file.qcow2>] [--ram 1024] [--cpus 2] [--virtio] [--vectras] [--headless] [--vnc :1]"
            exit 0
            ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
done

if [ -z "$IMAGE" ]; then
    echo "Specify --iso <path> or --qcow2 <path>" >&2
    exit 1
fi

CPU_MODEL="qemu32,+pae"
MACHINE="pc"
VGA_DEV="std"
NIC_DEV="e1000"
DISK_IF="ide"

if [ "$VIRTIO" = "1" ]; then
    NIC_DEV="virtio-net-pci"
    DISK_IF="virtio"
fi
if [ "$VECTRAS" = "1" ]; then
    # Recommended Dimensity 6400 / ARM64 TCG profile (2 vCPUs mapped to big A76 cores)
    CPU_MODEL="pentium3,+pae"
    VGA_DEV="std"
fi

ARGS=(
    -machine "$MACHINE"
    -cpu "$CPU_MODEL"
    -smp "$CPUS"
    -m "$RAM"
    -vga "$VGA_DEV"
    -device usb-ehci
    -device usb-tablet
    -netdev user,id=net0
    -device "${NIC_DEV},netdev=net0"
    -audiodev none,id=snd0
    -device AC97,audiodev=snd0
    -rtc base=utc
)

if [ -r /dev/kvm ] && [ -w /dev/kvm ] && [ "$VECTRAS" = "0" ]; then
    ARGS+=(-enable-kvm)
else
    ARGS+=(-accel tcg,thread=multi)
fi

if [ "$MODE" = "iso" ]; then
    ARGS+=(-cdrom "$IMAGE" -boot d)
else
    if [ "$DISK_IF" = "virtio" ]; then
        ARGS+=(-drive "file=${IMAGE},format=qcow2,if=virtio,cache=writeback,aio=threads" -boot c)
    else
        ARGS+=(-drive "file=${IMAGE},format=qcow2,if=ide,cache=writeback" -boot c)
    fi
fi

if [ "$HEADLESS" = "1" ]; then
    ARGS+=(-nographic -serial mon:stdio)
elif [ -n "$VNC" ]; then
    ARGS+=(-vnc "$VNC")
fi

exec qemu-system-i386 "${ARGS[@]}"
