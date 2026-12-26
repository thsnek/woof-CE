# Shared by the Linux slot updater and the ARM64 desktop overlay updater.
# Source only from the installed, trusted prefix.
ota_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ota_channel_file="$HOME/.config/velqi/update-channel"
ota_channel="$(cat "$ota_channel_file" 2>/dev/null || echo stable)"
case "$ota_channel" in stable|beta|development) ;; *) ota_channel="stable";; esac

ota_fetch() (
    set -euo pipefail
    local target="$1" dest="$2" tmp url
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT

    local -a urls=()
    if [ -n "${VELQI_OTA_ORIGINS:-}" ]; then
        for origin in $VELQI_OTA_ORIGINS; do
            urls+=("${origin%/}/v1/${ota_channel}.json")
        done
    else
        urls=(
            "https://velqios.dev/v1/${ota_channel}.json"
            "https://raw.githubusercontent.com/thsnek/velqios/velqi-updates/v1/${ota_channel}.json"
            "https://github.com/thsnek/velqios/releases/latest/download/velqi-android-${ota_channel}.json"
            "https://github.com/thsnek/velqios/releases/download/android-v0.2.2/velqi-android-${ota_channel}.json"
        )
    fi

    for url in "${urls[@]}"; do
        if curl --proto '=https' --proto-redir '=https' -fsSL --max-filesize 524288 --connect-timeout 8 --max-time 25 \
             "$url" -o "$tmp/envelope" 2>/dev/null &&
           jq -er .payload "$tmp/envelope" | base64 -d >"$tmp/data" 2>/dev/null &&
           jq -er .signature "$tmp/envelope" | base64 -d >"$tmp/signature" 2>/dev/null &&
           openssl dgst -sha256 -verify "$ota_dir/ota.pem" -signature "$tmp/signature" "$tmp/data" >/dev/null 2>&1; then
            jq -e --arg c "$ota_channel" --arg target "$target" '
              def valid_art:
                (.filename|type=="string" and test("^[a-zA-Z0-9][a-zA-Z0-9._+-]*$")) and
                (.url|type=="string" and startswith("https://github.com/thsnek/velqios/releases/download/")) and
                (.sha256|type=="string" and test("^[a-f0-9]{64}$")) and
                (.size_bytes|type=="number" and . > 0);
              select(.schema==1 and .channel==$c and .expires > now) |
              .targets[$target] |
              select(.target==$target and (.version|test("^[0-9]+([.][0-9]+){2,3}$"))) |
              if has("artifacts") then
                select((.artifacts|length)>0 and all(.artifacts[]; valid_art))
              else
                select(
                  (.desktop_overlay | valid_art) and
                  (if has("patch") then (.patch | valid_art) else true end) and
                  (if has("runtime") then (.runtime | valid_art) else true end) and
                  (if has("apk") then (.apk | valid_art) else true end)
                )
              end
            ' "$tmp/data" >"$tmp/target" ||
              { echo "No compatible signed release for $target ($ota_channel) or expired metadata." >&2; exit 1; }
            mv "$tmp/target" "$dest"
            date -u +%FT%TZ > "$dest.checked"
            printf '%s\n' "$url" > "$dest.source"
            jq -r --arg c "$ota_channel" '
              (.artifacts.overlay.size_bytes // .desktop_overlay.size_bytes // ([.artifacts[]?.size_bytes] | add) // 0) as $sz |
              "Channel: \($c) · Available: \(.version) · \($sz) bytes\n\(.release_notes // "")"
            ' "$dest"
            exit 0
        fi
    done
    echo "Cannot authenticate signed update metadata from velqios.dev or GitHub Releases. Check connectivity and retry." >&2
    exit 1
)

ota_newer() {
    [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$2" ]
}

ota_download() {
    local url="$1" hash="$2" dest="$3" part="${3}.$2.part"
    if [ ! -f "$part" ] || ! echo "$hash  $part" | sha256sum -c - >/dev/null 2>&1; then
        curl --proto '=https' --proto-redir '=https' -fL --retry 3 --retry-delay 2 --connect-timeout 15 --max-time 600 -C - -o "$part" "$url" || return 1
    fi
    if ! echo "$hash  $part" | sha256sum -c - >/dev/null 2>&1; then
        rm -f "$part"
        echo "SHA-256 verification failed for $(basename "$dest"). Retry to download a fresh copy." >&2
        return 1
    fi
    mv "$part" "$dest"
}
