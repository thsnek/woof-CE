# Shared by the Linux slot updater and the ARM64 desktop overlay updater.
# Source only from the installed, trusted prefix.
ota_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ota_channel_file="$HOME/.config/velqi/update-channel"
ota_channel="$(cat "$ota_channel_file" 2>/dev/null || echo stable)"
case "$ota_channel" in stable|beta|development) ;; *) echo "Invalid update channel" >&2; exit 1;; esac

ota_fetch() (
    set -euo pipefail
    local target="$1" dest="$2" tmp
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT
    for origin in https://updates.velqios.dev https://velqios.dev https://raw.githubusercontent.com/thsnek/velqios/velqi-updates; do
        if curl --proto '=https' --proto-redir '=https' -fsSL --max-filesize 524288 --connect-timeout 6 --max-time 20 \
             "$origin/v1/$ota_channel.json" -o "$tmp/envelope" &&
           jq -er .payload "$tmp/envelope" | base64 -d >"$tmp/data" &&
           jq -er .signature "$tmp/envelope" | base64 -d >"$tmp/signature" &&
           openssl dgst -sha256 -verify "$ota_dir/ota.pem" -signature "$tmp/signature" "$tmp/data" >/dev/null; then
            jq -e --arg c "$ota_channel" --arg target "$target" '
              select(.schema==1 and .channel==$c and .expires > now) |
              .targets[$target] |
              if $target=="standalone-arm64" then
                select(.package_name=="dev.velqios.desktop.mobile" and .arch=="arm64-v8a") |
                .artifacts={patch:.patch,apk:.apk}
              else . end | select(.target==$target and (.version|test("^[0-9]+([.][0-9]+){2,3}$")) and
              (.artifacts|length)>0 and all(.artifacts[];
              (.filename|test("^[a-zA-Z0-9][a-zA-Z0-9._+-]*$")) and
              (.url|startswith("https://github.com/thsnek/velqios/releases/download/")) and
              (.sha256|test("^[a-f0-9]{64}$")) and (.size_bytes>0)))' "$tmp/data" >"$tmp/target" ||
              { echo "No compatible signed release for $target ($ota_channel) or expired metadata" >&2; exit 1; }
            mv "$tmp/target" "$dest"
            date -u +%FT%TZ > "$dest.checked"
            jq -r '"Channel: \($c) · Available: \(.version) · \([.artifacts[].size_bytes]|add) bytes\n\(.release_notes)"' --arg c "$ota_channel" "$dest"
            exit 0
        fi
    done
    echo "Cannot authenticate update metadata. Check connectivity and retry." >&2
    exit 1
)
ota_newer() {
    [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$2" ]
}
ota_download() {
    local url="$1" hash="$2" dest="$3" part="${3}.$2.part"
    if [ ! -f "$part" ] || ! echo "$hash  $part" | sha256sum -c - >/dev/null 2>&1; then
        curl --proto '=https' --proto-redir '=https' --progress-bar -fL --retry 3 --connect-timeout 15 -C - -o "$part" "$url" || return 1
    fi
    if ! echo "$hash  $part" | sha256sum -c -; then
        rm -f "$part"
        echo "SHA-256 mismatch. Retry to download a fresh copy." >&2
        return 1
    fi
    mv "$part" "$dest"
}
