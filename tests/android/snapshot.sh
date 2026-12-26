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
printf '\177ELFbefore' > "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
for b in velqi-shell velqi-settings velqi-files velqi-terminal velqi-store velqi-sysmon velqi-updates; do
    printf '\177ELF' > "$VELQI_PREFIX/bin/$b"; chmod +x "$VELQI_PREFIX/bin/$b"
done
source <(sed '/^case "$CMD" in/,$d' android/velqi-android-update)
create_snapshot
printf '\177ELFchanged' > "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
echo 0.2.3 > "$VELQI_PREFIX/share/velqi/version"
echo in_progress > "$STATE_DIR/update.state"
cmd_rollback
grep -qx keep "$HOME/notes"
grep -qx keep "$VELQI_PREFIX/bin/other"
grep -qx 0.2.1 "$VELQI_PREFIX/share/velqi/version"
grep -q before "$VELQI_PREFIX/lib/aarch64-linux-gnu/libvelqi.so"
test ! -e "$STATE_DIR/update.state"
mkdir -p "$tmp/evil/sub" && echo x > "$tmp/evil/sub/f" && tar -czf "$tmp/evil.tar.gz" -C "$tmp/evil" ../evil/sub/f 2>/dev/null || true
if tar -tzf "$tmp/evil.tar.gz" | grep -q '^\.\./'; then
    ! validate_tar_entries "$tmp/evil.tar.gz"
fi
