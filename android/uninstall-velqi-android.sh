#!/usr/bin/env bash
# uninstall-velqi-android.sh — Cleanly remove Velqi Desktop from Android/Termux
# By default preserves personal files in ~/Documents, ~/Downloads, ~/Pictures, ~/Notes.
# Pass --purge to also remove Velqi configuration, snapshots, and PRoot container.
set -euo pipefail

PURGE=0
YES=0
while [ $# -gt 0 ]; do
    case "$1" in
        --purge) PURGE=1 ;;
        --yes|-y) YES=1 ;;
        --help|-h)
            echo "Usage: $0 [--purge] [--yes]"
            echo "  Default: removes Velqi binaries & session launchers while preserving personal files."
            echo "  --purge: also removes ~/.config/velqi, ~/.local/share/velqi snapshots, and PRoot Velqi files."
            exit 0
            ;;
    esac
    shift || true
done

STATE_DIR="${VELQI_STATE_DIR:-${HOME}/.local/share/velqi}"
BIN_DIR="${PREFIX:-${HOME}/.local}/bin"

if [ "$YES" -ne 1 ]; then
    echo "This will uninstall Velqi Desktop from Termux."
    [ "$PURGE" -eq 1 ] && echo "WARNING: --purge will also delete ~/.config/velqi and ~/.local/share/velqi."
    printf "Continue? [y/N]: "
    read -r ans
    case "$ans" in
        y|Y|yes|YES) ;;
        *) echo "Cancelled."; exit 0 ;;
    esac
fi

# Stop active session first
command -v velqi-stop >/dev/null 2>&1 && velqi-stop || true

# Remove host launcher scripts
for tool in velqi-start velqi-stop velqi-android-ctl velqi-android-audio velqi-android-clipboard velqi-android-osk velqi-android-update velqi-browser velqi-uninstall; do
    rm -f "${BIN_DIR}/${tool}"
done

# Remove native binaries if installed directly into $PREFIX
if [ -n "${PREFIX:-}" ]; then
    rm -f "${PREFIX}/bin"/velqi-* "${PREFIX}/lib/libvelqi.so"
    rm -rf "${PREFIX}/share/velqi"
fi

if [ "$PURGE" -eq 1 ]; then
    rm -rf "${HOME}/.config/velqi" "$STATE_DIR"
    echo "[velqi-uninstall] Purged Velqi Desktop binaries, configuration, and snapshots."
else
    rm -f "${STATE_DIR}/install.state" "${STATE_DIR}/runtime.conf"
    echo "[velqi-uninstall] Velqi Desktop removed. Personal files and ~/.config/velqi were preserved."
fi
