#!/usr/bin/env bash
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export HOME=$tmp/home VELQI_PREFIX=$tmp/guest VELQI_STATE_DIR=$tmp/state
mkdir -p "$HOME" "$VELQI_PREFIX"/{bin,share/velqi,share/applications,lib/aarch64-linux-gnu}
cp velqi/tools/ota.{pem,sh} "$VELQI_PREFIX/share/velqi/"
cp android/velqi-android-update "$VELQI_PREFIX/bin/"
echo keep > "$HOME/notes"
echo keep > "$VELQI_PREFIX/bin/other"
echo 0.2.1 > "$VELQI_PREFIX/share/velqi/version"
echo before > "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
source <(sed '/^case "$CMD" in/,$d' android/velqi-android-update)
create_snapshot
echo changed > "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
echo 0.2.2 > "$VELQI_PREFIX/share/velqi/version"
echo in_progress > "$STATE_DIR/update.state"
cmd_rollback
grep -qx keep "$HOME/notes"
grep -qx keep "$VELQI_PREFIX/bin/other"
grep -qx 0.2.1 "$VELQI_PREFIX/share/velqi/version"
grep -qx before "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
test ! -e "$STATE_DIR/update.state"
